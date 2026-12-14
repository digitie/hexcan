#ifndef HEXCAN_OTA_PROFILE_H
#define HEXCAN_OTA_PROFILE_H
#include "esp_http_server.h"
#include <stdbool.h>
typedef int (*hexcan_ota_reader_t)(void *ctx, uint32_t offset, uint8_t *data, size_t size);
bool hexcan_ota_install(uint32_t length, hexcan_ota_reader_t reader, void *ctx);
typedef enum { HEXCAN_UPDATE_FAILED, HEXCAN_UPDATE_C6_STAGED, HEXCAN_UPDATE_STM_APPLIED } hexcan_update_result_t;
hexcan_update_result_t hexcan_ota_receive(uint32_t length, hexcan_ota_reader_t reader, void *ctx, bool allow_stm);
void hexcan_ota_transport_run(const char *mode);
bool hexcan_diag_start(void);
bool hexcan_confirmed_app(void);
bool hexcan_hybrid_open(const uint8_t key[20], bool display);
bool hexcan_hybrid_active(void);
void hexcan_hybrid_tick(void);
esp_err_t hexcan_ota_upload(httpd_req_t *request);
#endif
