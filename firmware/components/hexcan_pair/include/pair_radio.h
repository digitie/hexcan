#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "canview_espnow.h"

#include "pair_role.h"

typedef enum {
    PAIR_LOG_READY = 1, PAIR_LOG_OFFER, PAIR_LOG_STAGED, PAIR_LOG_REJECTED,
    PAIR_LOG_HEALTH, PAIR_LOG_HEARTBEAT, PAIR_LOG_TEXT
} pair_log_event_t;

typedef struct {
    uint8_t bytes[CANVIEW_MAX_FRAME_SIZE];
    size_t length;
    int64_t received_us;
} pair_frame_t;

typedef struct {
    pair_role_t source;
    uint16_t event;
    uint32_t value, sequence;
    uint64_t uptime_ms;
    char text[97];
} pair_log_t;

/* Startup calls run in the application startup task. Subsequent starts reuse the binding. */
esp_err_t pair_radio_start(bool sender);
esp_err_t pair_radio_start_bound(void);
pair_role_t pair_radio_local_role(void);
uint64_t pair_radio_station_id(pair_role_t target);
bool pair_radio_select_update(pair_role_t target);
bool pair_radio_send(const uint8_t *frame, size_t length);
bool pair_radio_next(pair_frame_t *frame);
bool pair_radio_next_update(pair_frame_t *frame);
bool pair_radio_log_send(uint16_t event, uint32_t value);
bool pair_radio_log_text(const char *text);
bool pair_radio_log_next(pair_log_t *out);
uint64_t pair_radio_id(bool self);
void pair_radio_log_stats(void);

enum { PAIR_WAKE_QUERY=1, PAIR_WAKE_CHALLENGE, PAIR_WAKE_COMMIT, PAIR_WAKE_READY, PAIR_WAKE_BYTES=16 };
typedef struct {
    uint8_t magic[4], op, reserved[3];
    uint8_t request[PAIR_WAKE_BYTES], epoch[PAIR_WAKE_BYTES];
} pair_wake_t;
bool pair_radio_wake_available(void);
bool pair_radio_wake_send(pair_wake_t *frame);
bool pair_radio_wake_next(pair_wake_t *frame);
