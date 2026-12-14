#include "signal_view.h"
#include "esp_timer.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *cards[4], *names[4], *values[4], *states[4], *subtitle, *action;
static unsigned page;
static bool details;

static lv_obj_t *label(lv_obj_t *parent, int x, int y, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(obj, font, 0);
    return obj;
}

static void render(lv_timer_t *timer)
{
    (void)timer;
    static const char *const quality[] = {"Waiting", "Live", "Invalid", "Stale"};
    static const char *const ports[] = {"A.HS1","A.HS2","A.FT","B.HS1","B.HS2","B.FT"};
    hexcan_reading_t snapshot[SIGNAL_VIEW_MAX];
    signal_view_copy(snapshot);
    int64_t now = esp_timer_get_time() / 1000;
    signal_layout_t layout=signal_view_layout();
    unsigned pages = (layout.count + 3) / 4;
    if (page>=pages) { page=0; details=false; }
    lv_label_set_text_fmt(subtitle, "CAN   /   READ ONLY                  %u of %u", page+1, pages);
    for (unsigned i = 0; i < 4; ++i) {
        unsigned position=page*4+i;
        if (position>=layout.count) { lv_obj_set_hidden(cards[i],true); continue; }
        unsigned index=layout.order[position];
        const hexcan_signal_t *d = signal_view_definition(index);
        if (!d) { lv_obj_set_hidden(cards[i], true); continue; }
        lv_obj_set_hidden(cards[i], false);
        hexcan_reading_t r = snapshot[index];
        r.quality = hexcan_signal_quality(d, &r, now);
        lv_label_set_text(names[i], d->name);
        char text[32] = "--";
        const char *unit=d->unit;
        if (layout.fahrenheit && !strcmp(unit,"C")) {
            r.value=r.value*1.8+32;
            unit="F";
        }
        if (details) {
            snprintf(text, sizeof(text), "%s %lX", d->extended ? "X" : "S", (unsigned long)d->id);
        } else if (r.quality == SIGNAL_OK && r.label) {
            snprintf(text,sizeof(text),"%s",r.label);
        } else if (r.quality == SIGNAL_OK) {
            int n = snprintf(text, sizeof(text), "%.5g", r.value);
            if (n > 9) { snprintf(text, sizeof(text), "%.2g", r.value); }
        }
        lv_obj_set_style_text_font(values[i], details || strlen(text)>6 ?
                                   &lv_font_montserrat_20 : &lv_font_montserrat_32, 0);
        lv_label_set_text(values[i], text);
        lv_label_set_text_fmt(states[i], "%s   %s", details ? ports[d->port] : unit, quality[r.quality]);
        lv_obj_set_style_text_color(states[i], lv_color_hex(r.quality == SIGNAL_OK ? 0x82dec6 :
                                    r.quality == SIGNAL_WAIT ? 0x9ab2b1 : 0xffba69), 0);
    }
    lv_label_set_text(action, !details ? "Sources" : page + 1 < pages ? "Next page" : "Values");
}

static void switch_page(lv_event_t *event)
{
    (void)event;
    if (details) { page = (page + 1) % ((signal_view_layout().count + 3) / 4); }
    details = !details;
    render(NULL);
}

bool signal_screen_create(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_scrollable(screen, false);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x091214), 0);
    lv_label_set_text(label(screen, 22, 18, &lv_font_montserrat_32, 0xf0f5ee), "HexCAN");
    subtitle = label(screen, 24, 64, LV_FONT_DEFAULT, 0x82dec6);
    for (unsigned i=0; i<4; ++i) {
        lv_obj_t *card = cards[i] = lv_obj_create(screen);
        lv_obj_remove_style_all(card);
        lv_obj_set_scrollable(card, false);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(0x132225), 0);
        lv_obj_set_style_radius(card, 16, 0);
        lv_obj_set_size(card, 160, 125);
        lv_obj_set_pos(card, 18 + (i%2)*172, 98 + (i/2)*137);
        names[i] = label(card, 12, 12, LV_FONT_DEFAULT, 0x9ab2b1);
        values[i] = label(card, 12, 43, &lv_font_montserrat_32, 0xf0f5ee);
        states[i] = label(card, 12, 94, LV_FONT_DEFAULT, 0x82dec6);
    }
    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 162, 46);
    lv_obj_align(button, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x82dec6), 0);
    action = label(button, 0, 0, LV_FONT_DEFAULT, 0x091214);
    lv_obj_center(action);
    lv_obj_add_event_cb(button, switch_page, LV_EVENT_CLICKED, NULL);
    render(NULL);
    return lv_timer_create(render, 200, NULL) != NULL;
}
