#include "stm_program.h"
#include "stm_console.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { BODY=3101, ACK=0x79 };
typedef struct {
    uint8_t raw[BODY], flash[6144], uid[12], options[48], fifo[320], id[2];
    hexcan_stm_install_t image;
    hexcan_stm_install_t failed_boot;
    uint8_t failed_body[BODY];
    uint32_t addr, wrote, erases, resets, callbacks, last_write, running;
    uint8_t command, step;
    size_t head, tail;
    bool rom, held, bad_source, no_app, fail_write, corrupt, wrong_uid, bad_final, read_failed, final_read;
} part_t;

static void le(uint8_t *p,uint32_t n)
{
    for (int i=0;i<4;i++) { p[i]=(uint8_t)(n>>(8*i)); }
}
static void model_options(part_t *p)
{
    for (size_t i=0;i<48;i+=8) { for (int j=0;j<4;++j) { p->options[i+j+4]=(uint8_t)~p->options[i+j]; } }
}
static int source(void *ctx,uint32_t off,uint8_t *out,size_t n)
{
    part_t *p=ctx;
    assert(off+n<=BODY);
    if (n>75) { n=75; }
    memcpy(out,p->raw+off,n);
    return (int)n;
}
static void setup(part_t *p)
{
    memset(p,0,sizeof(*p));
    memset(p->flash,0xff,sizeof(p->flash));
    memset(p->uid,0xa3,12);
    p->id[0]=4; p->id[1]=0x69;
    p->image=(hexcan_stm_install_t){.slot='B',.length=BODY,.sequence=42,.read=source,.context=p};
    memcpy(p->image.uid,p->uid,12);
    for (size_t i=0;i<BODY;i++) { p->raw[i]=(uint8_t)(i+1); }
    le(p->raw,0x20004000); le(p->raw+4,STM_ROM_BASE+0x221);
    memcpy(p->raw+512,"HXG4APP2",8);
    le(p->raw+520,0x473); le(p->raw+524,2); le(p->raw+528,42); le(p->raw+532,~42U);
    le(p->raw+536,STM_ROM_BASE); le(p->raw+540,32);
    le(p->options,0x14c000aa); le(p->options+8,0x7fff);
    le(p->options+24,127); le(p->options+32,127);
    model_options(p);
}
static void push(part_t *p,const uint8_t *data,size_t n)
{
    assert(p->tail+n<=sizeof(p->fifo));
    memcpy(p->fifo+p->tail,data,n); p->tail+=n;
}
static void byte(part_t *p,uint8_t b) { push(p,&b,1); }
static uint8_t xors(const uint8_t *s,size_t n) { uint8_t v=0; while(n--) { v^=*s++; } return v; }

static bool tx(void *ctx,const uint8_t *s,size_t n)
{
    part_t *p=ctx;
    assert(p->rom && p->head==p->tail);
    p->tail=p->head=0;
    if (n==1 && *s==0x7f) { byte(p,ACK); return true; }
    if (!p->step) {
        assert(n==2 && (s[0]^s[1])==255);
        p->command=s[0];
        byte(p,ACK);
        if (s[0]==0) {
            const uint8_t r[]={4,0x31,0x02,0x11,0x31,0x44,ACK}; push(p,r,sizeof(r));
        } else if (s[0]==2) { byte(p,1); push(p,p->id,2); byte(p,ACK); }
        else { assert(s[0]==0x44 || s[0]==0x31 || s[0]==0x11); p->step=1; }
        return true;
    }
    if (p->command==0x44) {
        assert(n==5 && !s[0] && !s[1] && !s[2] && s[3]<2 && !xors(s,n));
        assert(s[3]==p->erases%2); ++p->erases;
        memset(p->flash+s[3]*2048,0xff,2048); p->step=0; byte(p,ACK); return true;
    }
    if (p->step==1) {
        assert(n==5 && !xors(s,n));
        p->addr=((uint32_t)s[0]<<24)|((uint32_t)s[1]<<16)|((uint32_t)s[2]<<8)|s[3];
        p->step=2; byte(p,ACK); return true;
    }
    p->step=0;
    size_t size=(size_t)s[0]+1;
    if (p->command==0x11) {
        assert(n==2 && (s[0]^s[1])==255);
        if (p->read_failed && p->addr==STM_ROM_BASE) { byte(p,0x1f); return true; }
        byte(p,ACK);
        if (p->addr==0x1fff7590) { assert(size==12); push(p,p->uid,12); }
        else if (p->addr==0x1fff75e0) { assert(size==2); byte(p,0); byte(p,2); }
        else if (p->addr==0x1fff7800) { assert(size==48); push(p,p->options,48); }
        else {
            assert(p->addr>=STM_ROM_BASE && p->addr-STM_ROM_BASE+size<=sizeof(p->flash));
            push(p,p->flash+p->addr-STM_ROM_BASE,size);
            if (p->corrupt && p->wrote) { p->fifo[p->tail-1]^=1; }
        }
    } else {
        assert(p->command==0x31 && n==size+2 && !xors(s,n) && !(size&7U));
        uint32_t off=p->addr-STM_ROM_BASE;
        assert(p->erases>=2 && !(p->erases%2) && off+size<=4096);
        if (p->fail_write) { byte(p,0x1f); return true; }
        memcpy(p->flash+off,s+1,size); ++p->wrote; p->last_write=off;
        if (!off) { assert(size==8 && !memcmp(p->flash,p->raw,BODY)); }
        byte(p,ACK);
    }
    return true;
}
static bool rx(void *ctx,uint8_t *out,size_t n,uint32_t timeout)
{
    part_t *p=ctx;
    assert(timeout>0 && timeout<=2500);
    if (p->tail-p->head<n) { return false; }
    memcpy(out,p->fifo+p->head,n); p->head+=n;
    return true;
}
static stm_digest_t hash(void *ctx,const hexcan_stm_install_t *img,bool flash)
{
    part_t *p=ctx;
    if (!flash) { return p->bad_source ? STM_DIGEST_MISMATCH : STM_DIGEST_MATCH; }
    stm_rom_link_t wire={ctx,tx,rx}; uint8_t got[256];
    bool equal=true;
    for(uint32_t off=0;off<img->length;) {
        size_t n=img->length-off; if(n>sizeof(got)) {n=sizeof(got);}
        if(!stm_rom_read(&wire,STM_ROM_BASE+off,got,n)) { return STM_DIGEST_ERROR; }
        const uint8_t *expected=img==&p->failed_boot ? p->failed_body : p->raw;
        if(memcmp(got,expected+off,n)) {equal=false;}
        off+=(uint32_t)n;
    }
    if (p->wrote && !p->last_write) {p->final_read=true;}
    return equal && !(p->bad_final && p->final_read) ? STM_DIGEST_MATCH : STM_DIGEST_MISMATCH;
}
static bool mode(void *ctx,bool rom,bool hold)
{
    part_t *p=ctx;
    p->rom=rom; p->held=hold; p->step=0; p->head=p->tail=0; ++p->resets;
    if (!rom && !hold && !memcmp(p->flash,p->raw,BODY)) { p->running=(uint32_t)p->image.sequence; }
    return true;
}
static bool info(void *ctx,hexcan_stm_info_t *i,uint32_t timeout)
{
    part_t *p=ctx;
    (void)timeout;
    if (!p->running || p->no_app) {return false;}
    *i=(hexcan_stm_info_t){.board=0x473,.layout=2,.release=p->running};
    memcpy(i->uid,p->uid,12); if (p->wrong_uid) {i->uid[1]++;}
    return true;
}
static void progress(void *ctx,slot_update_phase_t phase,uint32_t bytes)
{ (void)phase; assert(bytes<=BODY); ((part_t*)ctx)->callbacks++; }
static void remember(void *ctx,const hexcan_stm_install_t *img)
{
    part_t *p=ctx;
    p->failed_boot=*img;
    memcpy(p->failed_body,p->raw,BODY);
}
static slot_update_phase_t run(part_t *p)
{
    stm_program_io_t io={.wire={p,tx,rx},.hash=hash,.mode=mode,.info=info,.progress=progress,
        .initially_held=p->held,.remember_failed_boot=remember,.failed_boot=&p->failed_boot};
    return stm_program(&p->image,&io);
}
static void frames(void)
{
    hexcan_stm_info_t i={.board=0x473,.layout=2,.release=9}, out;
    memset(i.uid,0x42,12);
    uint8_t data[HEXCAN_STM_INFO_PACKET];
    for (unsigned side=0;side<2;++side) {
        size_t n=side ? hexcan_stm_info_reply(33,&i,data) : hexcan_stm_info_request(33,data);
        assert(n);
        canview_uart_stream_t stream={0};
        canview_wire_view_t v;
        for(size_t j=0;j<n;++j) {
            if (canview_uart_stream_feed(&stream,data[j],&v)!=CANVIEW_OK) {continue;}
            if (side) {assert(hexcan_stm_info_accept(&v,33,&out) && out.release==9 && !memcmp(i.uid,out.uid,12));}
            else {uint32_t seq; assert(hexcan_stm_info_is_request(&v,&seq) && seq==33);}
            assert(!hexcan_stm_info_accept(&v,34,&out));
        }
    }
}
int main(void)
{
    part_t p;
    frames();
    setup(&p); assert(run(&p)==SLOT_UPDATE_RUNNING && p.final_read && !p.held && !p.rom);
    unsigned count=p.wrote;
    assert(run(&p)==SLOT_UPDATE_RUNNING && p.wrote==count && p.erases==2);
    setup(&p); p.bad_source=true; assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); le(p.raw+4,STM_ROM_BASE+0x220); assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); p.raw[512]='?'; assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); memset(p.image.uid,255,12); assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); p.running=43; assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); p.running=4; p.wrong_uid=true; assert(run(&p)==SLOT_UPDATE_FAILED && !p.resets);
    setup(&p); memcpy(p.flash,p.raw,BODY); le(p.flash+528,43); le(p.flash+532,~43U);
    assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    p.image.restore_confirmed=true;
    assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    memset(p.flash,255,8);
    assert(run(&p)==SLOT_UPDATE_RUNNING && p.erases==2);
    setup(&p); memcpy(p.flash,p.raw,BODY); p.flash[BODY-1]^=1;
    assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    p.image.restore_confirmed=true; assert(run(&p)==SLOT_UPDATE_RUNNING && p.erases==2);
    setup(&p); p.image.uid[0]++; assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases && !p.rom);
    setup(&p); p.id[1]++; assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); p.options[4]^=1; assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); p.options[0]=0xbb; model_options(&p); assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); p.options[2]^=0x40; model_options(&p); assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); le(p.options+24,0); model_options(&p); assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); p.read_failed=true; assert(run(&p)==SLOT_UPDATE_FAILED && !p.erases);
    setup(&p); p.fail_write=true; assert(run(&p)==SLOT_UPDATE_HELD && p.held && !p.rom && !p.wrote);
    setup(&p); p.corrupt=true; assert(run(&p)==SLOT_UPDATE_HELD && p.held && p.flash[0]==255);
    setup(&p); p.bad_final=true; assert(run(&p)==SLOT_UPDATE_HELD && p.held && p.final_read);
    setup(&p); p.no_app=true; assert(run(&p)==SLOT_UPDATE_HELD && p.held && p.final_read);
    assert(p.failed_boot.sequence==42);
    p.image.sequence=41; le(p.raw+528,41); le(p.raw+532,~41U); p.raw[BODY-1]^=42;
    p.image.restore_confirmed=true; p.no_app=false;
    p.flash[BODY-2]^=1;
    assert(run(&p)==SLOT_UPDATE_HELD && p.held && p.erases==2);
    p.flash[BODY-2]^=1;
    assert(run(&p)==SLOT_UPDATE_RUNNING && !p.held && p.running==41 && p.erases==4);
    puts("AN3155 wire, option geometry, vector-last programming, readback and running identity OK");
}
