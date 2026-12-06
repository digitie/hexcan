#include "tpms_screen.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdio.h>

#define COLOR_BACKGROUND 0x091214
#define COLOR_PANEL      0x132225
#define COLOR_TEXT       0xf0f5ee
#define COLOR_MUTED      0x9ab2b1
#define COLOR_ACCENT     0x82dec6
#define COLOR_WARNING    0xffba69

static lv_obj_t *values[TPMS_WHEEL_COUNT];
static lv_obj_t *states[TPMS_WHEEL_COUNT];
static lv_obj_t *source_label;
static lv_obj_t *button_label;
static bool demo_active;
static tpms_snapshot_t latest;
static const tpms_snapshot_t demo = {
    .tenth_psi = {345U, 352U, 276U, 0U},
    .quality = TPMS_VERIFIED,
    .warning_mask = 1U << TPMS_RL,
    .unavailable_mask = 1U << TPMS_RR,
};

static lv_obj_t *label(lv_obj_t *parent, const char *text, int32_t x, int32_t y,
                       const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, text);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

static const char *source_status(tpms_quality_t quality)
{
    switch (quality) {
    case TPMS_VERIFIED:  return "ESP-NOW mock";
    case TPMS_STALE:     return "Data expired";
    case TPMS_CANDIDATE: return "Unverified data";
    case TPMS_ESTIMATED: return "Estimated data";
    default:             return "Waiting for data";
    }
}

static void render(void)
{
    const tpms_snapshot_t *data = demo_active ? &demo : &latest;
    const char *source = source_status(data->quality);
    if (data->quality == TPMS_CANDIDATE) {
        source = data->donor_diag ? "Donor diagnostic / candidate" : "Donor CAN / raw 0x593";
    }
    lv_label_set_text(source_label, demo_active ? "Demo data" : source);
    lv_label_set_text(button_label, demo_active ? "Exit demo" : "Show demo");
    for (tpms_wheel_t wheel = TPMS_FL; wheel < TPMS_WHEEL_COUNT; ++wheel) {
        const tpms_reading_t reading = tpms_reading(data, wheel);
        const char *status = "psi";
        uint32_t color = COLOR_TEXT;
        char detail[40];
        bool diagnostic = data->quality == TPMS_CANDIDATE && data->donor_diag;
        if (data->quality == TPMS_CANDIDATE && data->donor_raw) {
            lv_label_set_text_fmt(values[wheel], "%02X", (unsigned)data->raw[2+wheel]);
            status = "raw byte  /  -- C";
        } else if (reading == TPMS_NO_READING && (!diagnostic || (data->unavailable_mask & (1U << wheel)))) {
            lv_label_set_text(values[wheel], "--");
            color = COLOR_MUTED;
            status = "No reading";
        } else {
            const unsigned pressure = data->tenth_psi[wheel];
            lv_label_set_text_fmt(values[wheel], "%u.%u", pressure / 10U, pressure % 10U);
            if (reading == TPMS_WARNING) {
                status = (data->warning_mask & (1U << wheel)) ? "psi  /  Warning" : "psi  /  Low";
                color = COLOR_WARNING;
            }
        }
        if (data->has_temperature && (data->quality == TPMS_VERIFIED || diagnostic)) {
            if (data->temperature[wheel] == INT8_MIN) {
                snprintf(detail, sizeof(detail), "%s   /   -- C", status);
            } else {
                snprintf(detail, sizeof(detail), "%s   /   %d C", status, data->temperature[wheel]);
            }
            status = detail;
        }
        lv_obj_set_style_text_color(values[wheel], lv_color_hex(color), 0);
        lv_label_set_text(states[wheel], status);
        lv_obj_set_style_text_color(states[wheel], lv_color_hex(
            reading == TPMS_WARNING ? COLOR_WARNING : COLOR_MUTED), 0);
    }
}

static void toggle_demo(lv_event_t *event)
{
    (void)event;
    demo_active = !demo_active;
    render();
}

void tpms_screen_update(const tpms_snapshot_t *snapshot)
{
    if (snapshot != NULL) {
        latest = *snapshot;
        if (!demo_active) {
            render();
        }
    }
}

void tpms_screen_create(void)
{
    static const char *const positions[] = {
        "Front left", "Front right", "Rear left", "Rear right"
    };
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    label(screen, "TPMS", 24, 21, &lv_font_montserrat_32, COLOR_TEXT);
    source_label = label(screen, "", 26, 65, LV_FONT_DEFAULT, COLOR_ACCENT);

    for (tpms_wheel_t wheel = TPMS_FL; wheel < TPMS_WHEEL_COUNT; ++wheel) {
        lv_obj_t *card = lv_obj_create(screen);
        lv_obj_remove_style_all(card);
        lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_PANEL), 0);
        lv_obj_set_style_radius(card, 16, 0);
        lv_obj_set_size(card, 160, 125);
        lv_obj_set_pos(card, 18 + (wheel % 2) * 172, 103 + (wheel / 2) * 137);
        label(card, positions[wheel], 15, 13, LV_FONT_DEFAULT, COLOR_MUTED);
        values[wheel] = label(card, "", 14, 37, &lv_font_montserrat_40, COLOR_TEXT);
        states[wheel] = label(card, "", 16, 94, LV_FONT_DEFAULT, COLOR_MUTED);
    }

    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 152, 46);
    lv_obj_align(button, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_ACCENT), 0);
    button_label = lv_label_create(button);
    lv_obj_set_style_text_color(button_label, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_center(button_label);
    lv_obj_add_event_cb(button, toggle_demo, LV_EVENT_CLICKED, NULL);
    render();
}
