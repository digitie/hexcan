#pragma once
#include "pair_radio.h"
#include "can_stream.h"

/* Register once before starting either console. Pointers are valid only during the callback. */
typedef struct {
    void (*sample)(const hexcan_sample_t *);
    void (*log)(const pair_log_t *);
    bool (*view)(const char *line);
    void (*web)(bool enabled);
} hexcan_observer_t;
void hexcan_ota_observe(hexcan_observer_t callbacks);
