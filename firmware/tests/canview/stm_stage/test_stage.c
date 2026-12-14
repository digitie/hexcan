/* Exercise production staging and resume across torn writes. The verifier is
 * a deterministic test double. The native-image suite exercises the real keys. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#include "stm_stage.h"
#include "stm_floor.h"
#include "hexcan_stm_image.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"

enum { BANK = 0x20000, LEN = 2500, OFFSET = 65536, PREFIX = 89 };
static uint8_t flash[4 * BANK + 8192], upload[24 + OFFSET + LEN];
static const esp_partition_t part = {sizeof(flash), 4096};
static size_t cut_at, calls, erases;
static int torn_write = -1;
static bool available = true, installed = true, floor_readable = true;
static stm_floor_t confirmed;
static uint32_t offered = 1;
bool hexcan_stm_floor_read(const uint8_t id[12], stm_floor_t *out)
{
    (void)id; *out = confirmed; return floor_readable;
}
bool hexcan_stm_floor_confirm(const uint8_t id[12], const stm_floor_t *info)
{
    (void)id; assert(info->release >= confirmed.release); confirmed = *info; return true;
}
static const uint8_t uid[12] = {0xab,0x91};

const esp_partition_t *esp_partition_find_first(int t, int sub, const char *name)
{
    assert(t == ESP_PARTITION_TYPE_DATA && sub == 0x40 && !strcmp(name,"stmstage"));
    return available ? &part : NULL;
}
int esp_partition_read(const esp_partition_t *p, size_t off, void *data, size_t size)
{
    assert(off <= p->size && size <= p->size - off);
    memcpy(data, flash + off, size);
    return ESP_OK;
}
int esp_partition_write(const esp_partition_t *p, size_t off, const void *data, size_t size)
{
    assert(off <= p->size && size <= p->size - off);
    bool torn = torn_write == 0;
    if (torn_write >= 0) { --torn_write; }
    const uint8_t *src = data;
    for (size_t i=0; i<(torn ? size/2 : size); ++i) {
        assert((flash[off+i] & src[i]) == src[i]);
        flash[off+i] = src[i];
    }
    return torn ? -1 : ESP_OK;
}
int esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t size)
{
    assert(off <= p->size && size <= p->size - off && !(off % 4096) && !(size % 4096));
    ++erases;
    memset(flash + off, 0xff, size);
    return ESP_OK;
}
int esp_partition_mmap(const esp_partition_t *p, size_t off, size_t size, int mode, const void **data,
                       esp_partition_mmap_handle_t *handle)
{
    assert(off <= p->size && size <= p->size - off && mode == ESP_PARTITION_MMAP_DATA);
    *data = flash + off;
    *handle = 1;
    return ESP_OK;
}
void esp_partition_munmap(esp_partition_mmap_handle_t h) { assert(h == 1); }
uint32_t esp_rom_crc32_le(uint32_t seed, const uint8_t *data, size_t n)
{
    uint32_t crc = ~seed;
    for (size_t i=0; i<n; ++i) {
        crc ^= data[i];
        for (int b=0; b<8; ++b) { crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0); }
    }
    return ~crc;
}
bool hexcan_stm_image_open(const uint8_t *p, size_t n, const uint8_t key[64], hexcan_stm_image_info_t *o)
{
    assert(key[0] == 0x11);
    if (n != PREFIX || p[0] != 'V') { return false; }
    *o = (hexcan_stm_image_info_t){.length=LEN, .release=p[16], .body_size=LEN-512, .digest={0x21}};
    return true;
}
bool hexcan_stm_image_verify(const uint8_t *p, size_t n, const uint8_t key[64], hexcan_stm_image_info_t *o)
{
    assert(key[63] == 0x22);
    if (n != LEN) { return false; }
    for (size_t i=0; i<n; ++i) { if (p[i] != 0x21) { return false; } }
    *o = (hexcan_stm_image_info_t){.length=LEN, .release=offered, .body_size=LEN-512, .digest={0x21}};
    return true;
}
bool hexcan_stm_image_matches(const hexcan_stm_image_info_t *a,const hexcan_stm_image_info_t *b)
{
    return a->length == b->length && a->release == b->release && !memcmp(a->digest,b->digest,32);
}
bool hexcan_stm_image_body_digest(const uint8_t *p, size_t n, const hexcan_stm_image_info_t *i, uint8_t digest[32])
{
    assert(n == LEN && i->body_size == LEN-512 && p[512] == 0x21);
    memset(digest,0x38,32); return true;
}
static int read_upload(void *ctx,uint32_t off,uint8_t *data,size_t size)
{
    (void)ctx;
    if (off >= cut_at) { return -1; }
    if (size > 48) { size = 48; }
    if (size > cut_at - off) { size = cut_at - off; }
    memcpy(data, upload + off, size);
    return (int)size;
}
static bool install(const hexcan_stm_install_t *job)
{
    uint8_t buf[6];
    assert((job->slot == 'A' || job->slot == 'B') && !memcmp(job->uid,uid,12));
    assert(job->sequence == offered && job->length == LEN-512 && job->sha256[0] == 0x38);
    assert(job->read(job->context,LEN-512-512-6,buf,6)==6 && buf[5]==0x21);
    assert(job->read(job->context,LEN-512-5,buf,6)<0);
    ++calls;
    return installed;
}
static bool receive(void) { return hexcan_stm_receive_stage(sizeof(upload),read_upload,NULL); }
int main(void)
{
    memset(flash,0xff,sizeof(flash));
    memcpy(upload,"HXSTM001A",9);
    memcpy(upload+12,uid,sizeof(uid));
    upload[24]='V'; upload[24+12]=1; upload[24+16]=1;
    memset(upload+24+OFFSET,0x21,LEN);
    cut_at=sizeof(upload);
    hexcan_ota_set_stm_installer(install);
    assert(!hexcan_stm_resume_stage('A',uid,false));
    available=false; assert(!receive()); available=true;
    upload[9]=1; assert(!receive()); upload[9]=0;
    upload[24]='X'; assert(!receive()); upload[24]='V';
    assert(!hexcan_stm_receive_stage(sizeof(upload)-1,read_upload,NULL));
    assert(!erases && !calls);
    assert(receive() && calls==1);
    assert(hexcan_stm_resume_stage('A',uid,false));
    assert(!hexcan_stm_resume_stage('B',uid,false));
    uint8_t other[12]={1};
    assert(!hexcan_stm_resume_stage('A',other,false));
    upload[8]='B';
    upload[24+OFFSET-1]=1; assert(!receive()); upload[24+OFFSET-1]=0;
    upload[sizeof(upload)-1]^=1; assert(!receive()); upload[sizeof(upload)-1]^=1;
    cut_at=sizeof(upload)-2; assert(!receive()); cut_at=sizeof(upload);
    assert(calls==2);
    const size_t cuts[] = {0,1,23,24,24+PREFIX-1,24+PREFIX,24+OFFSET-1,24+OFFSET,
                           24+OFFSET+1,24+OFFSET+1024,sizeof(upload)-1};
    for (size_t i=0; i<sizeof(cuts)/sizeof(cuts[0]); ++i) {
        cut_at=cuts[i];
        assert(!receive());
        assert(!hexcan_stm_resume_stage('B',uid,false));
        assert(hexcan_stm_resume_stage('A',uid,false));
    }
    cut_at=sizeof(upload);
    /* Prefix, three data writes, and commit. A torn commit must remain invisible. */
    for (int write=0; write<5; ++write) {
        torn_write=write;
        assert(!receive());
        assert(!hexcan_stm_resume_stage('B',uid,false));
        assert(hexcan_stm_resume_stage('A',uid,false));
    }
    installed=false; assert(!receive());
    installed=true; assert(hexcan_stm_resume_stage('B',uid,false));
    flash[2*BANK+8192+LEN-1]^=1;
    assert(!hexcan_stm_resume_stage('B',uid,false));
    assert(hexcan_stm_resume_stage('A',uid,false));
    upload[8]='A'; offered=2; upload[24+16]=2;
    installed=false; assert(!receive());
    offered=1; installed=true; assert(hexcan_stm_resume_stage('A',uid,true));
    offered=2; assert(hexcan_stm_resume_stage('A',uid,false)); assert(confirmed.release==2);
    size_t before=erases;
    offered=1; upload[24+16]=1; assert(!receive() && erases==before);
    floor_readable=false; assert(!hexcan_stm_resume_stage('A',uid,true));
    return 0;
}
