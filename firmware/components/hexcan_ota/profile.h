#ifndef HEXCAN_OTA_PROFILE_H
#define HEXCAN_OTA_PROFILE_H
#include "esp_http_server.h"
#include <stdbool.h>
typedef int (*hexcan_ota_reader_t)(void *ctx, uint32_t offset, uint8_t *data, size_t size);
bool hexcan_ota_install(uint32_t length, hexcan_ota_reader_t reader, void *ctx);
void hexcan_ota_transport_run(const char *mode);
bool hexcan_diag_start(void);
bool hexcan_ota_trust_ready(void);
esp_err_t hexcan_ota_upload(httpd_req_t *request);
#endif
