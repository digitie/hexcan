#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#include "nvs_flash.h"
#include "stm_floor.h"

typedef struct { char space[14], key[14]; stm_floor_t floor; } row_t;
static row_t rows[3], pending;
static const char *opened;
static int init_error, commit_error;
static unsigned commits;

esp_err_t nvs_flash_init(void) { return init_error; }
esp_err_t nvs_open(const char *s, int mode, nvs_handle_t *h)
{
    for (unsigned i=0; i<3; ++i) {
        if (!strcmp(rows[i].space, s) || (mode==NVS_READWRITE && !rows[i].space[0])) {
            *h=i; opened=s; return ESP_OK;
        }
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *dst, size_t *n)
{
    for (unsigned i=h; i<3; ++i) {
        if (!strcmp(rows[i].space, opened) && !strcmp(rows[i].key, key)) {
            assert(*n == sizeof(stm_floor_t)); memcpy(dst, &rows[i].floor, *n); return ESP_OK;
        }
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *src, size_t n)
{
    (void)h;
    assert(n==sizeof(stm_floor_t) && strlen(opened)==13 && strlen(key)==13);
    strcpy(pending.space, opened); strcpy(pending.key, key); memcpy(&pending.floor,src,n);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{
    if (commit_error) { return commit_error; }
    while (h<3 && rows[h].space[0] && (strcmp(rows[h].space,pending.space) || strcmp(rows[h].key,pending.key))) { ++h; }
    assert(h<3); rows[h]=pending; ++commits; return ESP_OK;
}
void nvs_close(nvs_handle_t h) { (void)h; }

int main(void)
{
    uint8_t uid[12]={1,2,3,4,5,6,7,8,9,10,11,12};
    stm_floor_t release={.release=5,.digest={0x34}}, got;
    assert(hexcan_stm_floor_read(uid,&got) && !got.release);
    assert(hexcan_stm_floor_confirm(uid,&release) && hexcan_stm_floor_confirm(uid,&release) && commits==1);
    release.digest[1]++; assert(!hexcan_stm_floor_confirm(uid,&release));
    release.release=4; assert(!hexcan_stm_floor_confirm(uid,&release));
    uid[11]++; assert(hexcan_stm_floor_read(uid,&got) && !got.release);
    assert(hexcan_stm_floor_confirm(uid,&release));
    uid[0]++; assert(hexcan_stm_floor_read(uid,&got) && !got.release);
    assert(hexcan_stm_floor_confirm(uid,&release));
    uid[0]--; uid[11]--;
    assert(hexcan_stm_floor_read(uid,&got) && got.release==5 && got.digest[1]==0);
    commit_error=2; release.release=6; assert(!hexcan_stm_floor_confirm(uid,&release));
    assert(hexcan_stm_floor_read(uid,&got) && got.release==5);
    init_error=2; assert(!hexcan_stm_floor_read(uid,&got) && !hexcan_stm_floor_confirm(uid,&release));
    return 0;
}
