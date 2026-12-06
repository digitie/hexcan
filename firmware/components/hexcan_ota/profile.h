#ifndef HEXCAN_OTA_PROFILE_H
#define HEXCAN_OTA_PROFILE_H
#include "esp_http_server.h"
#include <stdbool.h>
#define HEXCAN_LAYOUT "c6-16m-ab4m-v1"
bool hexcan_ota_trust_ready(void);
esp_err_t hexcan_ota_upload(httpd_req_t *request);
#endif
