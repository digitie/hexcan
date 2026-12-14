#pragma once
#include "hexcan_signals.h"

bool signal_view_start(void);
bool signal_screen_create(void);
unsigned signal_view_count(void);
const hexcan_signal_t *signal_view_definition(unsigned index);
enum { SIGNAL_VIEW_MAX = 8 };
void signal_view_copy(hexcan_reading_t out[SIGNAL_VIEW_MAX]);

typedef struct {
    uint8_t order[SIGNAL_VIEW_MAX], count;
    bool fahrenheit;
} signal_layout_t;
signal_layout_t signal_view_layout(void);
