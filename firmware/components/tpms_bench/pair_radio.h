#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "canview_espnow.h"

typedef struct {
    uint8_t bytes[CANVIEW_MAX_FRAME_SIZE];
    size_t length;
    int64_t received_us;
} pair_frame_t;

esp_err_t pair_radio_start(bool sender);
bool pair_radio_send(const uint8_t *frame, size_t length);
bool pair_radio_next(pair_frame_t *frame);
uint64_t pair_radio_id(bool self);
void pair_radio_log_stats(void);
