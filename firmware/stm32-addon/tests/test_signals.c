#include "signal_profile.h"
#include <assert.h>

#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
#include "signal_view.c"

static hexcan_observer_t hook;
static pair_role_t role;
esp_err_t pair_radio_start(bool sender) { assert(!sender); return ESP_OK; }
pair_role_t pair_radio_local_role(void) { return role; }
void hexcan_ota_observe(hexcan_observer_t callbacks) { hook = callbacks; }
bool hexcan_stream_subscribe(hexcan_subscription_t f)
{
    return f.ports == 1 && f.format == 1 && f.id == 0x5a0 && f.mask == 0x7ff;
}

static void display(const hexcan_gw_frame_t *frame)
{
    assert(!signal_view_start());
    role = PAIR_ROLE_DISPLAY;
    assert(signal_view_start() && hook.sample && signal_view_count() == 4 && !signal_view_definition(4));
    assert(hook.view("312 F") && !hook.view("11 C") && !hook.view("5 F") && !hook.view("1 X"));
    signal_layout_t v=signal_view_layout();
    assert(v.count==3 && v.fahrenheit && v.order[0]==2);
    hexcan_reading_t values[SIGNAL_VIEW_MAX];
    hexcan_sample_t packet = {.frame=*frame, .generation=4, .received_us=12345};
    hook.sample(&packet);
    signal_view_copy(values);
    assert(values[1].value == -12.5 && values[1].received_ms == 12);
    packet.generation++;
    packet.frame.id++;
    hook.sample(&packet);
    signal_view_copy(values);
    for (unsigned i=0; i<4; ++i) { assert(values[i].quality == SIGNAL_WAIT); }
}

int main(void)
{
    hexcan_gw_frame_t frame = {.id=0x5a0, .len=8, .data={0xa0,0x0f,0xff,0x83,65,150}};
    display(&frame);
    double expected[] = {400, -12.5, 25, 75};
    for (unsigned i=0; i<4; ++i) {
        hexcan_reading_t r = {0};
        assert(hexcan_signal_quality(&profile[i], &r, 1) == SIGNAL_WAIT);
        assert(hexcan_signal_update(&profile[i], &r, &frame, 10));
        assert(r.value == expected[i] && hexcan_signal_quality(&profile[i], &r, 2009) == SIGNAL_OK);
        assert(hexcan_signal_quality(&profile[i], &r, 2010) == SIGNAL_STALE);
        assert(!hexcan_signal_update(&profile[i], &r, &frame, 9));
    }
    hexcan_reading_t r = {0};
    frame.flags = HEXCAN_GW_RTR;
    assert(!hexcan_signal_update(profile, &r, &frame, 1));
    frame.flags = HEXCAN_GW_IDE;
    assert(!hexcan_signal_update(profile, &r, &frame, 1));
    frame.flags = 0;
    frame.port = 3;
    assert(!hexcan_signal_update(profile, &r, &frame, 1));
    frame.port = 0;
    frame.data[5] = 201;
    assert(hexcan_signal_update(&profile[3], &r, &frame, 1) && r.quality == SIGNAL_INVALID);
    frame.len = 7;
    assert(hexcan_signal_update(profile, &r, &frame, 2) && r.quality == SIGNAL_INVALID);
    hexcan_signal_t d = {.width=32, .length=64, .bit=480, .little=true, .negative=true,
                         .min=-2147483648.0, .scale=1, .id=frame.id};
    frame.flags=HEXCAN_GW_FD;
    frame.len=64;
    frame.data[63]=128;
    assert(hexcan_signal_update(&d, &r, &frame, 3) && r.value == d.min);
    d = (hexcan_signal_t){.width=8, .length=64, .little=true, .scale=0.1, .max=0.3, .id=frame.id};
    frame.data[0]=3;
    assert(hexcan_signal_update(&d, &r, &frame, 4) && r.quality==SIGNAL_OK && r.value==0.3);
    frame.data[0]=4;
    assert(hexcan_signal_update(&d, &r, &frame, 4) && r.quality==SIGNAL_INVALID);
    hexcan_choice_t options[]={{3,"Three"}};
    d.mux_bit=8; d.mux_width=2; d.mux_value=3;
    d.choices=options; d.choice_count=1;
    frame.data[0]=3; frame.data[1]=1;
    assert(!hexcan_signal_update(&d,&r,&frame,4));
    frame.data[1]=3;
    assert(hexcan_signal_update(&d,&r,&frame,4) && r.label && !strcmp(r.label,"Three"));
    d.bit=505;
    assert(hexcan_signal_update(&d, &r, &frame, 4) && r.quality == SIGNAL_INVALID);
}
