#include "signal_view.h"
#include "signal_profile.h"
#include "hexcan_observer.h"
#include "freertos/FreeRTOS.h"
#include <string.h>

enum { COUNT = sizeof(profile) / sizeof(profile[0]) };
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static hexcan_reading_t readings[COUNT];
static signal_layout_t layout = {.order={0,1,2,3,4,5,6,7},.count=COUNT};

signal_layout_t signal_view_layout(void)
{
    portENTER_CRITICAL(&lock);
    signal_layout_t result=layout;
    portEXIT_CRITICAL(&lock);
    return result;
}

/* VIEW 312 F selects three cards by one-based index. Volatile for bench use. */
static bool configure(const char *text)
{
    signal_layout_t candidate={0};
    unsigned used=0;
    while (*text && *text!=' ') {
        unsigned i=(unsigned)(*text++ - '1');
        if (i>=COUNT || (used&(1U<<i))) { return false; }
        candidate.order[candidate.count++]=(uint8_t)i;
        used|=1U<<i;
    }
    if (!candidate.count || (strcmp(text," C") && strcmp(text," F"))) { return false; }
    candidate.fahrenheit=text[1]=='F';
    portENTER_CRITICAL(&lock);
    layout=candidate;
    portEXIT_CRITICAL(&lock);
    return true;
}

unsigned signal_view_count(void) { return COUNT; }
const hexcan_signal_t *signal_view_definition(unsigned i) { return i < COUNT ? &profile[i] : NULL; }

static void sample(const hexcan_sample_t *s)
{
    /* Only the Display console writes. Decode outside the LVGL and scheduler locks. */
    static uint32_t generation;
    static hexcan_reading_t pending[COUNT];
    if (s->generation != generation) {
        generation = s->generation;
        memset(pending, 0, sizeof(pending));
    }
    for (unsigned i = 0; i < COUNT; ++i) {
        hexcan_signal_update(&profile[i], &pending[i], &s->frame, s->received_us / 1000);
    }
    portENTER_CRITICAL(&lock);
    memcpy(readings, pending, sizeof(readings));
    portEXIT_CRITICAL(&lock);
}

void signal_view_copy(hexcan_reading_t out[SIGNAL_VIEW_MAX])
{
    _Static_assert((int)COUNT <= (int)SIGNAL_VIEW_MAX, "Display profile too large");
    if (!out) { return; }
    portENTER_CRITICAL(&lock);
    memcpy(out, readings, sizeof(readings));
    portEXIT_CRITICAL(&lock);
}

bool signal_view_start(void)
{
    if (pair_radio_start(false) != ESP_OK || pair_radio_local_role() != PAIR_ROLE_DISPLAY) { return false; }
    hexcan_ota_observe((hexcan_observer_t){.sample=sample,.view=configure});
    return hexcan_stream_subscribe((hexcan_subscription_t)PROFILE_FILTER);
}
