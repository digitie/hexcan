#include "stm_program.h"
#include <string.h>

bool stm_program_source(const hexcan_stm_install_t *img,uint32_t off,uint8_t *p,size_t n)
{
    if (!img || !img->read || !p || off>img->length || n>img->length-off) { return false; }
    while (n) {
        int got=img->read(img->context,off,p,n);
        if (got<=0 || (size_t)got>n) { return false; }
        n-=(size_t)got; off+=(uint32_t)got; p+=got;
    }
    return true;
}
static bool same_target(const hexcan_stm_info_t *i,const hexcan_stm_install_t *img)
{
    return i->board==0x473 && i->layout==3 && !memcmp(i->uid,img->uid,12);
}
static uint32_t little32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static uint32_t descriptor_release(const uint8_t p[32])
{
    uint32_t release=little32(p+16);
    return !memcmp(p,"HXG4APP3",8) && little32(p+8)==0x473 && little32(p+12)==3 &&
           little32(p+20)==~release && little32(p+24)==STM_ROM_BASE && little32(p+28)==32 ? release : 0;
}
static bool rewrite(const hexcan_stm_install_t *img,const stm_program_io_t *io)
{
    const stm_rom_link_t *wire=&io->wire;
    uint8_t data[256], actual[256];
    io->progress(wire->ctx,SLOT_UPDATE_ERASE,0);
    for (uint32_t page=0;page<(img->length+STM_ROM_PAGE-1)/STM_ROM_PAGE;++page) {
        if (!stm_rom_erase(wire,page)) { return false; }
    }
    /* Commit the vector doubleword only after the rest passed readback.
     * Interruption within the page erase or final doubleword still requires recovery. */
    for (uint32_t off=8;off<img->length;) {
        size_t n=img->length-off;
        if (n>sizeof(data)) { n=sizeof(data); }
        size_t aligned=(n+7U)&~(size_t)7U;
        memset(data,0xff,aligned);
        if (!stm_program_source(img,off,data,n) || !stm_rom_write(wire,off,data,aligned) ||
            !stm_rom_read(wire,STM_ROM_BASE+off,actual,aligned) || memcmp(data,actual,aligned)) { return false; }
        off+=(uint32_t)n;
        io->progress(wire->ctx,SLOT_UPDATE_WRITE,off);
    }
    return stm_program_source(img,0,data,8) && stm_rom_write(wire,0,data,8);
}
slot_update_phase_t stm_program(const hexcan_stm_install_t *img,const stm_program_io_t *io)
{
    if (!img || !io || !img->sequence || img->sequence>INT32_MAX ||
        img->length<=0x220 || img->length>STM_ROM_LIMIT || !img->read ||
        (img->slot!='A' && img->slot!='B')) { return SLOT_UPDATE_FAILED; }
    void *ctx=io->wire.ctx;
    uint8_t header[32],vector[8];
    bool nonzero=false, programmed=false;
    for (size_t i=0;i<12;++i) { nonzero|=img->uid[i]!=0; programmed|=img->uid[i]!=255; }
    if (!nonzero || !programmed ||
        !stm_program_source(img,0x200,header,sizeof(header)) || descriptor_release(header)!=img->sequence ||
        !stm_program_source(img,0,vector,sizeof(vector))) { return SLOT_UPDATE_FAILED; }
    uint32_t entry=little32(vector+4), code=entry & ~UINT32_C(1);
    if (little32(vector)!=0x20004000U || !(entry&1U) || code<STM_ROM_BASE+0x220U ||
        code>STM_ROM_BASE+img->length-2U) { return SLOT_UPDATE_FAILED; }
    if (io->hash(ctx,img,false)!=STM_DIGEST_MATCH) { return SLOT_UPDATE_FAILED; }
    hexcan_stm_info_t ident;
    io->progress(ctx,SLOT_UPDATE_PROBE,0);
    if (!io->initially_held && io->info(ctx,&ident,250) &&
        (!same_target(&ident,img) || ident.release>img->sequence)) { return SLOT_UPDATE_FAILED; }
    io->progress(ctx,SLOT_UPDATE_ROM,0);
    bool hold=io->initially_held;
    if (!io->mode(ctx,true,false) || !stm_rom_identify(&io->wire,img->uid,img->length)) { goto cleanup; }
    if (!stm_rom_read(&io->wire,STM_ROM_BASE+0x200,header,sizeof(header)) ||
        !stm_rom_read(&io->wire,STM_ROM_BASE,vector,sizeof(vector))) { goto cleanup; }
    uint32_t previous=descriptor_release(header);
    bool blank_vector=little32(vector)==UINT32_MAX && little32(vector+4)==UINT32_MAX;
    if (previous>img->sequence) {
        if (!img->restore_confirmed) { goto cleanup; }
        if (!blank_vector) {
            const hexcan_stm_install_t *failed=io->failed_boot;
            if (!io->initially_held || !failed || failed->sequence!=previous ||
                failed->slot!=img->slot || memcmp(failed->uid,img->uid,12) ||
                io->hash(ctx,failed,true)!=STM_DIGEST_MATCH) { goto cleanup; }
        }
    }
    /* Avoid unnecessary wear for a repeated installation, but always verify
     * the actual flash and freshly query the running application. */
    stm_digest_t existing=io->hash(ctx,img,true);
    if (existing==STM_DIGEST_ERROR) { goto cleanup; }
    if (existing==STM_DIGEST_MISMATCH) {
        if (previous==img->sequence && !blank_vector && !img->restore_confirmed) { goto cleanup; }
        hold=true;
        if (!rewrite(img,io)) { goto cleanup; }
        io->progress(ctx,SLOT_UPDATE_VERIFY,img->length);
        if (io->hash(ctx,img,true)!=STM_DIGEST_MATCH) { goto cleanup; }
    }
    hold=true;
    io->progress(ctx,SLOT_UPDATE_BOOT,img->length);
    if (!io->mode(ctx,false,false)) { goto cleanup; }
    if (!io->info(ctx,&ident,10000)) {
        io->remember_failed_boot(ctx,img);
        goto cleanup;
    }
    if (!same_target(&ident,img) || ident.release!=img->sequence) { goto cleanup; }
    return SLOT_UPDATE_RUNNING;
cleanup:
    if (!io->mode(ctx,false,hold)) { return SLOT_UPDATE_HELD; }
    return hold ? SLOT_UPDATE_HELD : SLOT_UPDATE_FAILED;
}
