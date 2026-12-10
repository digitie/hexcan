#include "stm_rom.h"
#include <string.h>

/* AN4286 Rev 17, G473 SPI1. Only single-page erase and bounded application
 * writes are exposed. For erase/write quiet times see DS12712, Flash memory
 * characteristics (2 KiB erase <=24.47 ms; 256 B program <=2.7 ms). */
enum { SOF=0x5a, ACK=0x79, NACK=0x1f, GET=0x00, GET_ID=0x02, READ=0x11, WRITE=0x31, ERASE=0x44 };
static bool begin(const stm_rom_link_t *io)
{
    return io && io->select && io->exchange && io->now_ms && io->wait_ms && io->select(io->ctx,true);
}

static bool end(const stm_rom_link_t *io,bool ok)
{
    return io->select(io->ctx,false) && ok;
}

static bool ack(const stm_rom_link_t *io,uint32_t timeout)
{
    const uint8_t echo=ACK;
    uint32_t start=io->now_ms(io->ctx);
    /* First zero is the BUSY clock; its simultaneous input is undefined. */
    if (!io->exchange(io->ctx,NULL,NULL,1)) { return false; }
    do {
        uint8_t status;
        if (!io->exchange(io->ctx,NULL,&status,1)) { return false; }
        if (status==ACK || status==NACK) {
            return io->exchange(io->ctx,&echo,NULL,1) && status==ACK;
        }
        /* Bound use of the controller CPU while the ROM is busy. */
        if (!io->wait_ms(io->ctx,1)) { return false; }
    } while ((uint32_t)(io->now_ms(io->ctx)-start)<timeout);
    return false;
}
static bool command(const stm_rom_link_t *io,uint8_t code)
{
    const uint8_t bytes[]={SOF,code,(uint8_t)~code};
    return io->exchange(io->ctx,bytes,NULL,sizeof(bytes)) && ack(io,350);
}
static uint8_t checksum(const uint8_t *p,size_t n)
{
    uint8_t c=0;
    while(n--) { c^=*p++; }
    return c;
}
static bool address(const stm_rom_link_t *io,uint32_t value)
{
    uint8_t p[5]={(uint8_t)(value>>24),(uint8_t)(value>>16),(uint8_t)(value>>8),(uint8_t)value};
    p[4]=checksum(p,4);
    return io->exchange(io->ctx,p,NULL,sizeof(p)) && ack(io,350);
}
bool stm_rom_read(const stm_rom_link_t *io,uint32_t addr,uint8_t *p,size_t n)
{
    if (!n || n>256 || !p || !begin(io)) { return false; }
    const uint8_t count=(uint8_t)(n-1), bytes[]={count,(uint8_t)~count};
    bool ok=command(io,READ) && address(io,addr) && io->exchange(io->ctx,bytes,NULL,2) &&
            ack(io,350) && io->exchange(io->ctx,NULL,NULL,1) && io->exchange(io->ctx,NULL,p,n);
    return end(io,ok);
}
static bool response(const stm_rom_link_t *io,uint8_t cmd,uint8_t *bytes,size_t capacity,size_t *size)
{
    if (!begin(io)) { return false; }
    uint8_t n=0;
    bool ok=command(io,cmd) && io->exchange(io->ctx,NULL,NULL,1) &&
            io->exchange(io->ctx,NULL,&n,1) && (size_t)n+1<=capacity;
    *size=(size_t)n+1;
    return end(io,ok && io->exchange(io->ctx,NULL,bytes,*size) && ack(io,350));
}
static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
bool stm_rom_identify(const stm_rom_link_t *io,const uint8_t uid[12],uint32_t body_size)
{
    const uint8_t sync=SOF;
    uint8_t bytes[64], options[48], device_uid[12];
    size_t n;
    bool some=false, programmed=false;
    if (!uid) { return false; }
    for (size_t i=0;i<12;++i) { some |= uid[i]!=0; programmed |= uid[i]!=255; }
    if (!some || !programmed || !body_size || body_size>STM_ROM_LIMIT || !begin(io)) { return false; }
    bool synced=end(io,io->exchange(io->ctx,&sync,NULL,1) && ack(io,800));
    if (!synced || !response(io,GET,bytes,sizeof(bytes),&n) || n<5 ||
        !memchr(bytes+1,GET_ID,n-1) || !memchr(bytes+1,ERASE,n-1) ||
        !memchr(bytes+1,WRITE,n-1) || !memchr(bytes+1,READ,n-1) ||
        !response(io,GET_ID,bytes,sizeof(bytes),&n) || n!=2 || bytes[0]!=0x04 || bytes[1]!=0x69 ||
        !stm_rom_read(io,0x1fff7590U,device_uid,sizeof(device_uid)) || memcmp(device_uid,uid,12) ||
        !stm_rom_read(io,0x1fff75e0U,bytes,2) || bytes[0]!=0 || bytes[1]!=2 ||
        !stm_rom_read(io,0x1fff7800U,options,sizeof(options))) { return false; }
    /* RM0440 category 3. DBANK=1 -> 2 KiB pages in bank 1. Check BOOT0
     * selection, normal mapping, NRST input, RDP0, WRP and securable areas. */
    uint32_t op=le32(options);
    /* Reserved option bits can have device-specific production values.
     * Compare the redundant inverse for all policy-relevant fields. */
    static const uint32_t masks[]={0x34d000ffU,0x7fffU,0x7fffU,0x007f007fU,0x007f007fU,0x100ffU};
    for (size_t i=0;i<6;++i) {
        if (((le32(options+8*i)^le32(options+8*i+4)) & masks[i])!=masks[i]) { return false; }
    }
    const uint32_t required=(1U<<22)|(1U<<23)|(1U<<26);
    uint32_t nrst=(op>>28)&3U;
    if ((op&255)!=0xaa || (op&required)!=required || (op&(1U<<20)) ||
        (nrst!=1 && nrst!=3) || (le32(options+40)&0x100ffU)) { return false; }
    uint32_t last=(body_size-1)/STM_ROM_PAGE;
    for (size_t offset=24;offset<=32;offset+=8) {
        uint32_t w=le32(options+offset), begin=w&127U, end=(w>>16)&127U;
        if (begin<=end && begin<=last) { return false; }
    }
    uint32_t pcrop_start=le32(options+8)&0x7fffU;
    uint32_t pcrop_end=le32(options+16)&0x7fffU;
    return pcrop_start>pcrop_end || pcrop_start*8U >= (last+1)*STM_ROM_PAGE;
}
bool stm_rom_erase(const stm_rom_link_t *io,uint32_t page)
{
    if (page>=STM_ROM_LIMIT/STM_ROM_PAGE || !begin(io)) { return false; }
    const uint8_t count[3]={0,0,0}; /* one page - 1 (MSB first) and independent XOR */
    uint8_t p[3]={(uint8_t)(page>>8),(uint8_t)page,0};
    p[2]=checksum(p,2);
    bool ok=command(io,ERASE) && io->exchange(io->ctx,count,NULL,sizeof(count)) && ack(io,350) &&
            io->exchange(io->ctx,p,NULL,sizeof(p)) && io->wait_ms(io->ctx,30) && ack(io,2500);
    return end(io,ok);
}
bool stm_rom_write(const stm_rom_link_t *io,uint32_t off,const uint8_t *data,size_t n)
{
    if (!data || !n || n>256 || (n&7U) || (off&7U) || off>STM_ROM_LIMIT-n || !begin(io)) { return false; }
    uint8_t p[258];
    p[0]=(uint8_t)(n-1);
    memcpy(p+1,data,n);
    p[n+1]=checksum(p,n+1);
    bool ok=command(io,WRITE) && address(io,STM_ROM_BASE+off) &&
            io->exchange(io->ctx,p,NULL,n+2) && io->wait_ms(io->ctx,4) && ack(io,1000);
    return end(io,ok);
}
