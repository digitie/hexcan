#include "gateway_console.h"
#include "can_stream.h"
#include "hexcan_spi_mailbox.h"
#include "hexcan_ota.h"
#include "gateway_profile.h"
#include "donor_ingress.h"
#include "tpms_bench.h"
#include "slot_gateway.h"
#include "slot_uart.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { CAPTURE_DEPTH = 128, ALL_PORTS = 0x3f };
typedef struct {
    hexcan_gw_frame_t frame;
    uint64_t received_us;
    uint32_t generation, serial, session;
} capture_item_t;

static gateway_profile_t draft;
static portMUX_TYPE state_lock = portMUX_INITIALIZER_UNLOCKED;
static hexcan_gw_config_t active;
static char applied_alias[GATEWAY_PORTS][GATEWAY_ALIAS_BYTES];
static hexcan_gw_filter_t active_filter[GATEWAY_PORTS];
static uint32_t generation;
static bool running;
static donor_ingress_t donor;
static atomic_bool ready;
static atomic_uint capture_session, capture_mask, capture_serial, capture_lost;
static QueueHandle_t capture_queue;

static const char *const formats[] = {"CLASSIC", "FD", "BRS", "AUTO"};
static const char *const filter_modes[] = {"ALL", "MATCH", "OFF"};
static const char *const states[] = {"OFFLINE", "SCANNING", "LOCKED", "FAULT", "AMBIGUOUS"};

static void display_frame(const capture_item_t *item)
{
    const hexcan_gw_frame_t *f = &item->frame;
    static const char hex[] = "0123456789ABCDEF";
    char payload[129] = "-";
    if (!(f->flags & HEXCAN_GW_RTR) && f->len) {
        for (unsigned j = 0; j < f->len; ++j) {
            payload[j * 2] = hex[f->data[j] >> 4];
            payload[j * 2 + 1] = hex[f->data[j] & 15U];
        }
        payload[f->len * 2] = 0;
    }
    printf("HXFRAME %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu64 " %" PRIu64
           " %s %02x %02x %08" PRIx32 " %u %s\n", item->session, item->serial,
           item->generation, item->received_us, f->time_us, gateway_port_names[f->port],
           (unsigned)f->flags, (unsigned)f->origin, f->id, (unsigned)f->len, payload);
}

static void report_losses(uint32_t session)
{
    for (char slot = 'A'; slot <= 'B'; ++slot) {
        slot_gateway_status_t s;
        if (!slot_uart_gateway_status(slot, &s) || !s.active) { continue; }
        for (unsigned i = 0; i < 3; ++i) {
            printf("HXLOSS %" PRIu32 " %" PRIu32 " %s %" PRIu32 " %" PRIu32
                   " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
                   session, s.generation, gateway_port_names[(unsigned)(slot - 'A') * 3 + i],
                   (uint32_t)atomic_load(&capture_lost), s.port[i].rx_lost, s.port[i].tx_lost,
                   s.dropped, s.refused);
        }
    }
}

/* One slot summary or port per interval, independent of the USB capture mask. */
static void gateway_diagnostic(unsigned cycle)
{
    enum { SLOT_STEPS = 1 + 2 * HEXCAN_GW_SLOT_PORTS, STEPS = 2 * SLOT_STEPS };
    unsigned slot_index = (cycle % STEPS) / SLOT_STEPS;
    unsigned step = cycle % SLOT_STEPS;
    char slot = slot_index ? 'B' : 'A';
    slot_gateway_status_t status;
    if (!slot_uart_gateway_status(slot, &status) || !status.active) { return; }
    if (step == 0) {
        if (status.health_valid && (cycle / STEPS) % 2) {
            hexcan_diag_info("stm", "%c g=%" PRIu32 " stk=%" PRIu32 " gap=%" PRIu32 " err=%" PRIu32,
                             slot, status.generation, status.health.stack_free, status.health.max_gap_ms,
                             status.health.first_fault);
            return;
        }
        hexcan_diag_info("gw", "%c g=%" PRIu32 " q=%u/%u pk=%u full=%" PRIu32 " exp=%" PRIu32 " rej=%" PRIu32,
                         slot, status.generation, (unsigned)status.queued, (unsigned)status.capacity,
                         (unsigned)status.peak, status.queue_full, status.expired, status.refused);
        return;
    }
    unsigned index = (step - 1) % HEXCAN_GW_SLOT_PORTS;
    unsigned port = slot_index * HEXCAN_GW_SLOT_PORTS + index;
    portENTER_CRITICAL(&state_lock);
    bool current = running && status.generation == generation;
    hexcan_gw_filter_t filter = active_filter[port];
    unsigned route=active.routes[port];
    portEXIT_CRITICAL(&state_lock);
    if (!current) { return; }
    /* Radio text has a 125 ms minimum gap. Send at most one line per step. */
    if (step <= HEXCAN_GW_SLOT_PORTS && status.health_valid && (cycle / STEPS) % 2) {
        const hexcan_port_health_t *h = &status.health.port[index];
        hexcan_diag_info("stm", "%s q=%u/%u tx=%u/%u full=%" PRIu32 " ev=%" PRIu32 " exp=%" PRIu32,
                         gateway_port_names[port], (unsigned)h->rx_depth, (unsigned)h->rx_peak,
                         (unsigned)h->tx_depth, (unsigned)h->tx_peak, h->rx_full, h->evicted, h->expired);
    } else if (step <= HEXCAN_GW_SLOT_PORTS) {
        const hexcan_gw_status_t *bus = &status.port[index];
        hexcan_diag_info("gw", "%s %s/%u rx=%" PRIu32 " tx=%" PRIu32 " rl=%" PRIu32 " tl=%" PRIu32 " f=%" PRIu32,
                         gateway_port_names[port], filter_modes[filter.mode], (unsigned)filter.count,
                         bus->rx_count, bus->tx_count, bus->rx_lost, bus->tx_lost, status.filtered[index]);
    } else if ((cycle / STEPS) % 4 == 3) {
        const hexcan_gw_status_t *bus=&status.port[index];
        hexcan_diag_info("gw", "%s g=%" PRIu32 " mode=%s state=%u route=%02x filter=%s/%u",
                         gateway_port_names[port], status.generation, bus->mode ? "RW":"RO",
                         (unsigned)bus->state, route, filter_modes[filter.mode], (unsigned)filter.count);
    } else if (status.health_valid && (cycle / STEPS) % 2) {
        const hexcan_port_health_t *h = &status.health.port[index];
        hexcan_diag_info("stm", "%s tx_full=%" PRIu32 " tx_exp=%" PRIu32 " bus_lost=%" PRIu32,
                         gateway_port_names[port], h->tx_full, h->tx_expired, h->bus_lost);
    } else if (filter.count) {
        unsigned number = (cycle / STEPS / 2) % filter.count;
        const hexcan_gw_filter_rule_t *rule = &filter.rule[number];
        hexcan_diag_info("gw", "%s g=%" PRIu32 " rule=%u id=%08" PRIx32 "/%08" PRIx32 " flags=%02x/%02x src=%u",
                         gateway_port_names[port], status.generation, number + 1, rule->id, rule->mask,
                         (unsigned)rule->flags, (unsigned)rule->flag_mask, (unsigned)rule->origin);
    }
}

static void capture_worker(void *ignored)
{
    (void)ignored;
    int64_t report_at = 0, diagnostic_at = 0;
    unsigned diagnostic_step = 0;
    capture_item_t item;
    for (;;) {
        bool received = xQueueReceive(capture_queue, &item, pdMS_TO_TICKS(100)) == pdPASS;
        uint32_t session = atomic_load(&capture_session);
        unsigned mask = atomic_load(&capture_mask);
        if (received && mask && item.session == session) {
            portENTER_CRITICAL(&state_lock);
            bool current = running && item.generation == generation;
            portEXIT_CRITICAL(&state_lock);
            if (current) { display_frame(&item); }
        }
        int64_t now = esp_timer_get_time();
        if (atomic_load(&ready) && now >= diagnostic_at) {
            gateway_diagnostic(diagnostic_step);
            ++diagnostic_step;
            diagnostic_at = now + 250000;
        }
        if (mask && now >= report_at) {
            report_losses(session);
            report_at = now + 1000000;
        }
    }
}

static void observe_gateway(char slot, uint32_t peer_generation, const hexcan_gw_frame_t *f)
{
    if ((slot != 'A' && slot != 'B') || !hexcan_gw_frame_valid(f) ||
        f->port / 3U != (unsigned)(slot - 'A')) { return; }
    uint8_t destinations = 0;
    portENTER_CRITICAL(&state_lock);
    bool current = running && generation == peer_generation;
    bool subscribed = current && hexcan_gw_filter_matches(&active_filter[f->port], f);
    if (current && f->origin == HEXCAN_GW_RAW) {
        destinations = hexcan_gw_destinations(&active, f);
    }
    portEXIT_CRITICAL(&state_lock);
    if (subscribed && f->origin == HEXCAN_GW_RAW && !f->flags && (f->id == 0x593U || f->id == 0x7deU)) {
        slot_gateway_status_t status;
        if (slot_uart_gateway_status(slot, &status) && status.active && status.generation == peer_generation &&
            status.port[f->port % 3U].state == HEXCAN_GW_LOCKED) {
            canview_wire_can_batch_t batch;
            uint64_t now = (uint64_t)esp_timer_get_time();
            portENTER_CRITICAL(&state_lock);
            bool complete = donor_ingress_receive(&donor, peer_generation, status.port[f->port % 3U].rx_lost,
                                                   f, now, &batch);
            portEXIT_CRITICAL(&state_lock);
            if (complete) { (void)tpms_bench_donor_publish(&batch, peer_generation); }
        }
    }
    /* STM handles same-slot routes before publishing raw RX. */
    unsigned first = slot == 'A' ? 3 : 0;
    for (unsigned p = first; p < first + 3; ++p) {
        if (destinations & (1U << p)) {
            (void)slot_uart_gateway_forward(slot, slot == 'A' ? 'B' : 'A', p, peer_generation, f);
        }
    }
    if (subscribed) { hexcan_stream_publish(peer_generation, f); }
    uint32_t session = atomic_load(&capture_session);
    if (subscribed && (atomic_load(&capture_mask) & (1U << f->port))) {
        capture_item_t item = {.frame=*f, .received_us=(uint64_t)esp_timer_get_time(),
                               .generation=peer_generation, .serial=atomic_fetch_add(&capture_serial,1) + 1,
                               .session=session};
        if (xQueueSend(capture_queue, &item, 0) != pdPASS) { atomic_fetch_add(&capture_lost, 1); }
    }
}

static bool profile_nvs(bool write)
{
    uint8_t data[GATEWAY_PROFILE_BYTES];
    size_t size = sizeof(data);
    if (nvs_flash_init() != ESP_OK || (write && !gateway_profile_pack(&draft, data))) { return false; }
    nvs_handle_t h;
    if (nvs_open("hexcan_gw", write ? NVS_READWRITE : NVS_READONLY, &h) != ESP_OK) { return false; }
    esp_err_t error;
    if (write) {
        error = nvs_set_blob(h, "profile", data, size);
        if (error == ESP_OK) { error = nvs_commit(h); }
    } else {
        error = nvs_get_blob(h, "profile", data, &size);
    }
    nvs_close(h);
    return error == ESP_OK && (write || gateway_profile_unpack(&draft, data, size));
}

static void stop(void)
{
    portENTER_CRITICAL(&state_lock);
    running = false;
    donor_ingress_select(&donor, DONOR_INGRESS_OFF, 0);
    tpms_bench_donor_epoch(0);
    portEXIT_CRITICAL(&state_lock);
    hexcan_stream_generation(0);
    slot_uart_gateway_stop();
}

static bool apply(bool arm)
{
    if (!hexcan_gw_config_valid(&draft.config)) { return false; }
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        if (!hexcan_gw_filter_valid(&draft.filter[i])) { return false; }
    }
    hexcan_gw_config_t candidate = draft.config;
    unsigned required = 0;
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        if (!arm) {
            candidate.port[i].mode = 0;
            candidate.routes[i] = 0;
        }
        if (candidate.port[i].mode || candidate.routes[i]) {
            required |= (1U << i) | candidate.routes[i];
        }
    }
    stop();
    slot_inventory_t inventory = slot_uart_inventory();
    unsigned online = (inventory.a == SLOT_ONLINE ? 0x07 : 0) |
                      (inventory.b == SLOT_ONLINE ? 0x38 : 0);
    if (!online || (required & ~online) || generation == UINT32_MAX) { return false; }
    portENTER_CRITICAL(&state_lock);
    uint32_t next = ++generation;
    portEXIT_CRITICAL(&state_lock);
    for (unsigned i = 0; i < 2; ++i) {
        if (!(online & (0x07U << (i * 3)))) { continue; }
        slot_gateway_status_t result;
        if (!slot_uart_gateway_apply((char)('A' + i), next, &candidate,
                                     &draft.filter[i * HEXCAN_GW_SLOT_PORTS], &result)) {
            if (hexcan_gw_filters_enabled(&draft.filter[i * HEXCAN_GW_SLOT_PORTS])) {
                printf("HXGW FILTER slot=%c NOT_APPLIED\n", (char)('A' + i));
            }
            stop();
            return false;
        }
    }
    portENTER_CRITICAL(&state_lock);
    active = candidate;
    memcpy(applied_alias,draft.alias,sizeof(applied_alias));
    memcpy(active_filter, draft.filter, sizeof(active_filter));
    running = true;
    uint8_t selected = draft.donor ? (uint8_t)(draft.donor - 1U) : DONOR_INGRESS_OFF;
    bool enabled = selected < GATEWAY_PORTS && (online & (1U << selected));
    donor_ingress_select(&donor, enabled ? selected : DONOR_INGRESS_OFF, enabled ? next : 0);
    tpms_bench_donor_epoch(enabled ? next : 0);
    portEXIT_CRITICAL(&state_lock);
    hexcan_stream_generation(next);
    return true;
}

static uint32_t boot_id;

bool gateway_console_start(void)
{
    boot_id = esp_random();
    gateway_profile_default(&draft);
    capture_queue = xQueueCreate(CAPTURE_DEPTH, sizeof(capture_item_t));
    if (!capture_queue) { return false; }
    if (xTaskCreate(capture_worker, "can-capture", 4096, NULL, 2, NULL) != pdPASS) {
        vQueueDelete(capture_queue);
        return false;
    }
    slot_uart_gateway_listen(observe_gateway);
    return true;
}

void gateway_console_restore(void)
{
    /* Use the RX-only, SPI capture off defaults when there is no saved profile. */
    (void)profile_nvs(false);
    /* Allow a freshly reset Add-on to answer its first inventory poll. */
    TickType_t wait = pdMS_TO_TICKS(300);
    vTaskDelay(wait ? wait : 1);
    printf("HXGW BOOT %s\n", apply(false) ? "RO" : "PENDING");
    atomic_store(&ready, true);
}

static bool decimal(const char *s, uint32_t *value)
{
    *value = 0;
    if (!strcmp(s, "AUTO") || !strcmp(s, "-")) { return true; }
    if (!*s) { return false; }
    for (; *s; ++s) {
        if (*s < '0' || *s > '9' || *value > (UINT32_MAX - (unsigned)(*s - '0')) / 10U) { return false; }
        *value = *value * 10U + (unsigned)(*s - '0');
    }
    return true;
}

static bool set_port(int port, char **args)
{
    hexcan_gw_port_t p = {0};
    if (port < 0 || !decimal(args[1], &p.nominal_bps) || !decimal(args[2], &p.data_bps)) { return false; }
    if (!strcmp(args[0], "RW")) { p.mode = 1; }
    else if (strcmp(args[0], "RO")) { return false; }
    while (p.format < sizeof(formats)/sizeof(formats[0]) && strcmp(args[3], formats[p.format])) { ++p.format; }
    hexcan_gw_config_t test = draft.config;
    test.port[port] = p;
    if (!hexcan_gw_config_valid(&test)) { return false; }
    draft.config = test;
    return true;
}

static bool link_ports(int from, int to, const char *direction)
{
    if (from < 0 || to < 0 || from == to) { return false; }
    hexcan_gw_config_t test = draft.config;
    if (!strcmp(direction, "OFF")) {
        test.routes[from] &= (uint8_t)~(1U << to);
        test.routes[to] &= (uint8_t)~(1U << from);
    } else if (!strcmp(direction, "UNI") || !strcmp(direction, "BI")) {
        test.routes[from] |= (uint8_t)(1U << to);
        if (!strcmp(direction, "BI")) { test.routes[to] |= (uint8_t)(1U << from); }
        else { test.routes[to] &= (uint8_t)~(1U << from); }
    } else {
        return false;
    }
    if (!hexcan_gw_config_valid(&test)) { return false; }
    draft.config = test;
    return true;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
    if (c >= 'A' && c <= 'F') { return c - 'A' + 10; }
    return -1;
}

static bool parse_hex(const char *s, uint32_t *out)
{
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { s += 2; }
    size_t length = strlen(s);
    if (!length || length > 8) { return false; }
    *out = 0;
    for (unsigned i = 0; i < length; ++i) {
        int digit = hex_digit(s[i]);
        if (digit < 0) { return false; }
        *out = (*out << 4U) | (uint32_t)digit;
    }
    return true;
}

static bool edit_filter(int port, const char *name, char **arg, size_t count)
{
    if (count == 4 && (port >= 0 || !strcmp(name, "ALL"))) {
        uint8_t mode = HEXCAN_GW_FILTER_ALL;
        if (!strcmp(arg[3], "OFF")) { mode = HEXCAN_GW_FILTER_OFF; }
        else if (strcmp(arg[3], "ALL")) { return false; }
        for (unsigned p = 0; p < GATEWAY_PORTS; ++p) {
            if (port < 0 || (unsigned)port == p) { draft.filter[p] = (hexcan_gw_filter_t){.mode=mode}; }
        }
        return true;
    }
    if (port < 0 || count < 7 || count > 9 || strcmp(arg[3], "ADD")) { return false; }
    hexcan_gw_filter_t filter = draft.filter[port];
    if (filter.count == HEXCAN_GW_FILTER_RULES) { return false; }
    hexcan_gw_filter_rule_t rule = {.flag_mask=HEXCAN_GW_IDE};
    if (!strcmp(arg[4], "EXT")) { rule.flags = HEXCAN_GW_IDE; }
    else if (strcmp(arg[4], "STD")) { return false; }
    if (!parse_hex(arg[5], &rule.id) || !parse_hex(arg[6], &rule.mask)) { return false; }
    if (count >= 8) {
        static const struct { const char *name; uint8_t flags, mask; } kinds[] = {
            {"ANY", 0, 0}, {"CLASSIC", 0, HEXCAN_GW_FD | HEXCAN_GW_RTR},
            {"FD", HEXCAN_GW_FD, HEXCAN_GW_FD}, {"BRS", HEXCAN_GW_BRS, HEXCAN_GW_BRS},
            {"DATA", 0, HEXCAN_GW_RTR}, {"RTR", HEXCAN_GW_RTR, HEXCAN_GW_RTR}
        };
        unsigned i = 0;
        while (i < sizeof(kinds) / sizeof(kinds[0]) && strcmp(arg[7], kinds[i].name)) { ++i; }
        if (i == sizeof(kinds) / sizeof(kinds[0])) { return false; }
        rule.flags |= kinds[i].flags;
        rule.flag_mask |= kinds[i].mask;
    }
    if (count == 9) {
        if (!strcmp(arg[8], "RX")) { rule.origin = HEXCAN_GW_ORIGIN_RX; }
        else if (!strcmp(arg[8], "ECHO")) { rule.origin = HEXCAN_GW_ORIGIN_ECHO; }
        else if (strcmp(arg[8], "ANY")) { return false; }
    }
    filter.mode = HEXCAN_GW_FILTER_MATCH;
    filter.rule[filter.count++] = rule;
    if (!hexcan_gw_filter_valid(&filter)) { return false; }
    draft.filter[port] = filter;
    return true;
}

static bool send_frame(int port, char **args)
{
    if (port < 0) { return false; }
    hexcan_gw_frame_t frame = {.port=(uint8_t)port};
    if (!strcmp(args[0], "EXT")) { frame.flags = HEXCAN_GW_IDE; }
    else if (strcmp(args[0], "STD")) { return false; }
    if (!strcmp(args[1], "FD")) { frame.flags |= HEXCAN_GW_FD; }
    else if (!strcmp(args[1], "BRS")) { frame.flags |= HEXCAN_GW_FD | HEXCAN_GW_BRS; }
    else if (!strcmp(args[1], "RTR")) { frame.flags |= HEXCAN_GW_RTR; }
    else if (strcmp(args[1], "CLASSIC")) { return false; }
    size_t digits = strlen(args[2]);
    if (!digits || digits > 8) { return false; }
    for (size_t i = 0; i < digits; ++i) {
        int v = hex_digit(args[2][i]);
        if (v < 0) { return false; }
        frame.id = (frame.id << 4) | (uint32_t)v;
    }
    if (frame.flags & HEXCAN_GW_RTR) {
        if (args[3][0] < '0' || args[3][0] > '8' || args[3][1]) { return false; }
        frame.len = (uint8_t)(args[3][0] - '0');
    } else if (strcmp(args[3], "-")) {
        digits = strlen(args[3]);
        if ((digits & 1U) || digits > 2 * sizeof(frame.data)) { return false; }
        frame.len = (uint8_t)(digits / 2);
        for (unsigned i = 0; i < frame.len; ++i) {
            int hi = hex_digit(args[3][2 * i]), lo = hex_digit(args[3][2 * i + 1]);
            if (hi < 0 || lo < 0) { return false; }
            frame.data[i] = (uint8_t)(hi * 16 + lo);
        }
    }
    portENTER_CRITICAL(&state_lock);
    uint32_t current = running && active.port[port].mode ? generation : 0;
    portEXIT_CRITICAL(&state_lock);
    return current && hexcan_gw_frame_valid(&frame) && slot_uart_gateway_send(current, &frame);
}

static void status(void)
{
    portENTER_CRITICAL(&state_lock);
    uint8_t source = donor.generation ? donor.port : DONOR_INGRESS_OFF;
    portEXIT_CRITICAL(&state_lock);
    printf("HXGW DONOR wanted=%s applied=%s\n",
           draft.donor ? gateway_port_names[draft.donor - 1U] : "OFF",
           source < GATEWAY_PORTS ? gateway_port_names[source] : "OFF");
    for (unsigned i = 0; i < 2; ++i) {
        slot_gateway_status_t s = {0};
        (void)slot_uart_gateway_status((char)('A' + i), &s);
        printf("HXGW SLOT %c online=%u supported=%u active=%u generation=%" PRIu32 " accepted=%" PRIu32
               " dropped=%" PRIu32 " refused=%" PRIu32 "\n", (char)('A' + i),
               (unsigned)s.online, (unsigned)s.supported, (unsigned)s.active, s.generation, s.accepted, s.dropped, s.refused);
        const uint32_t *histo = s.route_us;
        printf("HXGW PERF %c boot=%08" PRIx32 " us=%" PRId64 " blocks=%" PRIu32 " size=%u bins="
               "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 "\n",
               (char)('A'+i), boot_id, s.sampled_us, s.spi_blocks, (unsigned)HEXCAN_SPI_BLOCK,
               histo[0],histo[1],histo[2],histo[3],histo[4],histo[5],histo[6],histo[7]);
        if (s.health_valid) {
            printf("HXGW HEALTH %c stack_free=%" PRIu32 " gap_ms=%" PRIu32 " first=%" PRIu32 "\n",
                   (char)('A' + i), s.health.stack_free, s.health.max_gap_ms, s.health.first_fault);
            for (unsigned j = 0; j < HEXCAN_GW_SLOT_PORTS; ++j) {
                const hexcan_port_health_t *h = &s.health.port[j];
                printf("HXGW QUEUE %s rx=%u/%u tx=%u/%u full=%" PRIu32 " evicted=%" PRIu32
                       " expired=%" PRIu32 " tx_full=%" PRIu32 " tx_expired=%" PRIu32 " bus_lost=%" PRIu32 "\n",
                       gateway_port_names[i * 3 + j], (unsigned)h->rx_depth, (unsigned)h->rx_peak,
                       (unsigned)h->tx_depth, (unsigned)h->tx_peak, h->rx_full, h->evicted, h->expired,
                       h->tx_full, h->tx_expired, h->bus_lost);
            }
        } else { printf("HXGW HEALTH %c UNAVAILABLE\n", (char)('A' + i)); }
        printf("HXGW TXQ %c queued=%u capacity=%u peak=%u full=%" PRIu32 " expired=%" PRIu32 "\n",
               (char)('A' + i), (unsigned)s.queued, (unsigned)s.capacity, (unsigned)s.peak, s.queue_full, s.expired);
        for (unsigned j = 0; j < 3; ++j) {
            unsigned p = i * 3 + j;
            const hexcan_gw_port_t *d = &draft.config.port[p];
            const hexcan_gw_status_t *v = &s.port[j];
            printf("HXGW PORT %s name=%s wanted=%s/%s/%" PRIu32 "/%" PRIu32 " route_mask=%02x"
                   " actual=%s/%s/%s/%" PRIu32 "/%" PRIu32 " observed=%02x rx=%" PRIu32 " tx=%" PRIu32
                   " rx_lost=%" PRIu32 " tx_lost=%" PRIu32 "\n", gateway_port_names[p],
                   draft.alias[p][0] ? draft.alias[p] : "-", d->mode ? "RW" : "RO", formats[d->format],
                   d->nominal_bps, d->data_bps, (unsigned)draft.config.routes[p],
                   s.active && v->state < sizeof(states)/sizeof(states[0]) ? states[v->state] : "OFFLINE",
                   v->mode ? "RW" : "RO", v->format < 4 ? formats[v->format] : "?",
                   v->nominal_bps, v->data_bps, (unsigned)v->observed, v->rx_count, v->tx_count, v->rx_lost, v->tx_lost);
            portENTER_CRITICAL(&state_lock);
            unsigned mode = active_filter[p].mode;
            bool applies = running && s.active && s.generation == generation;
            portEXIT_CRITICAL(&state_lock);
            printf("HXGW FILTER %s wanted=%s rules=%u active=%s filtered=%" PRIu32 "\n",
                   gateway_port_names[p], filter_modes[draft.filter[p].mode], (unsigned)draft.filter[p].count,
                   applies ? filter_modes[mode] : "INACTIVE", s.filtered[j]);
            for (unsigned r = 0; r < draft.filter[p].count; ++r) {
                const hexcan_gw_filter_rule_t *rule = &draft.filter[p].rule[r];
                printf("HXGW RULE %s id=%08" PRIx32 " mask=%08" PRIx32 " flags=%02x flag_mask=%02x origin=%u\n",
                       gateway_port_names[p], rule->id, rule->mask, (unsigned)rule->flags,
                       (unsigned)rule->flag_mask, (unsigned)rule->origin);
            }
        }
    }
}

/* USB console owns the pending transfer. Never apply or persist on import. */
static gateway_import_t upload;
static int64_t profile_deadline;

static void profile_command(size_t count, char **arg)
{
    uint32_t offset, crc;
    bool ok=false;
    int64_t now=esp_timer_get_time();
    if (count==3 && !strcmp(arg[2],"EXPORT")) {
        uint8_t bytes[GATEWAY_PROFILE_BYTES];
        if (gateway_profile_pack(&draft,bytes)) {
            printf("HXPROFILE BEGIN %u %08" PRIx32 "\n",(unsigned)sizeof(bytes),gateway_profile_crc(bytes,sizeof(bytes)));
            for (size_t i=0;i<sizeof(bytes);i+=32) {
                char hex[65];
                for (size_t j=0;j<32 && i+j<sizeof(bytes);++j) {
                    snprintf(hex+2*j,3,"%02x",(unsigned)bytes[i+j]);
                }
                printf("HXPROFILE DATA %u %s\n",(unsigned)i,hex);
            }
            ok=true;
        }
        upload.size=0;
    } else if (count==5 && !strcmp(arg[2],"BEGIN") && decimal(arg[3],&offset) && parse_hex(arg[4],&crc)) {
        ok=gateway_profile_begin(&upload,offset,crc);
    } else if (now<profile_deadline && count==5 && !strcmp(arg[2],"DATA") && decimal(arg[3],&offset)) {
        uint8_t block[32];
        size_t n=strlen(arg[4]);
        if (n && n<=sizeof(block)*2 && !(n%2)) {
            for (size_t i=0;i<n;i+=2) {
                int hi=hex_digit(arg[4][i]), lo=hex_digit(arg[4][i+1]);
                if (hi<0 || lo<0) { goto done; }
                block[i/2]=(uint8_t)((hi<<4)|lo);
            }
            ok=gateway_profile_write(&upload,offset,block,n/2);
        }
    } else if (now<profile_deadline && count==3 && !strcmp(arg[2],"FINISH")) {
        ok=gateway_profile_finish(&upload,&draft);
    }
done:
    if (!ok) { upload.size=0; }
    profile_deadline=now+5000000;
    puts(ok ? "HXPROFILE OK" : "HXPROFILE REFUSED");
    fflush(stdout);
}

void gateway_console_run(const char *line)
{
    if (!atomic_load(&ready)) { puts("HXGW NOT_READY"); return; }
    char buffer[224], *arg[9], *next = NULL;
    if (!line || strlen(line) >= sizeof(buffer)) { puts("HXGW INVALID"); return; }
    strcpy(buffer, line);
    size_t count = 0;
    for (char *t = strtok_r(buffer, " ", &next); t; t = strtok_r(NULL, " ", &next)) {
        if (count == sizeof(arg) / sizeof(arg[0])) { puts("HXGW INVALID"); return; }
        arg[count++] = t;
    }
    if (count < 2) { puts("HXGW INVALID"); return; }
    const char *cmd = arg[1];
    if (!strcmp(cmd,"PROFILE")) { profile_command(count,arg); return; }
    upload.size=0;
    int p = count >= 3 ? gateway_profile_port(&draft, arg[2]) : -1;
    bool ok = false;
    if (count == 2 && !strcmp(cmd, "STATUS")) { status(); return; }
    if ((count == 3 || count == 4) && !strcmp(cmd, "IDS")) {
        uint32_t cursor = 0;
        hexcan_ids_page_t page;
        if (p < 0 || (count == 4 && (arg[3][0] < '0' || arg[3][0] > '9' || !decimal(arg[3], &cursor))) ||
            cursor >= HEXCAN_IDS_END || !slot_uart_gateway_ids((uint8_t)p, (uint16_t)cursor, &page)) {
            puts("HXGW IDS UNAVAILABLE");
            return;
        }
        printf("HXGW IDS %s boot=%08" PRIx32 " revision=%" PRIu32 " cursor=%u next=%u count=%u overflow=%u\n",
               gateway_port_names[p], page.boot, page.revision, (unsigned)page.cursor, (unsigned)page.next,
               (unsigned)page.count, (unsigned)page.overflow);
        for (uint8_t i = 0; i < page.count; ++i) {
            uint32_t entry = page.entries[i];
            printf("HXGW ID %s %s %08" PRIx32 " rx=%u tx=%u\n", gateway_port_names[p],
                   (entry & HEXCAN_IDS_EXT) ? "EXT" : "STD", entry & HEXCAN_IDS_ID_MASK,
                   (unsigned)((entry & HEXCAN_IDS_RX) != 0), (unsigned)((entry & HEXCAN_IDS_TX) != 0));
        }
        return;
    }
    if (count == 7 && !strcmp(cmd, "SEND")) {
        if (p<0 || (strcmp(gateway_port_names[p],arg[2]) && strcmp(applied_alias[p],arg[2]))) {
            puts("HXGW SEND REFUSED");
            return;
        }
        printf("HXGW SEND %s\n", send_frame(p, arg + 3) ? "QUEUED" : "REFUSED");
        return;
    }
    if (count == 2 && !strcmp(cmd, "STOP")) { stop(); ok = true; }
    else if (count == 3 && !strcmp(cmd, "STOP") && (!strcmp(arg[2], "A") || !strcmp(arg[2], "B"))) {
        slot_uart_gateway_stop_slot(arg[2][0]);
        portENTER_CRITICAL(&state_lock);
        uint8_t source = donor.generation ? donor.port : DONOR_INGRESS_OFF;
        portEXIT_CRITICAL(&state_lock);
        slot_gateway_status_t live;
        if (source < GATEWAY_PORTS && (!slot_uart_gateway_status((char)('A' + source / 3U), &live) ||
                                      !live.active)) {
            portENTER_CRITICAL(&state_lock);
            donor_ingress_select(&donor, DONOR_INGRESS_OFF, 0);
            tpms_bench_donor_epoch(0);
            portEXIT_CRITICAL(&state_lock);
        }
        ok = true;
    }
    else if (count == 2 && !strcmp(cmd, "APPLY")) { ok = apply(false); }
    else if (count == 2 && !strcmp(cmd, "ARM")) { ok = apply(true); }
    else if (count == 2 && !strcmp(cmd, "SAVE")) { ok = profile_nvs(true); }
    else if (count == 2 && !strcmp(cmd, "LOAD")) { ok = profile_nvs(false); }
    else if (count == 2 && !strcmp(cmd, "DEFAULTS")) { gateway_profile_default(&draft); ok = true; }
    else if (count == 3 && !strcmp(cmd, "DONOR") && (p >= 0 || !strcmp(arg[2], "OFF"))) {
        draft.donor = p >= 0 ? (uint8_t)(p + 1) : 0;
        ok = true;
    }
    else if (count >= 4 && !strcmp(cmd, "FILTER")) { ok = edit_filter(p, arg[2], arg, count); }
    else if (count == 7 && !strcmp(cmd, "PORT")) { ok = set_port(p, arg + 3); }
    else if (count == 4 && p >= 0 && !strcmp(cmd, "NAME")) {
        ok = gateway_profile_alias(&draft, p, strcmp(arg[3], "-") ? arg[3] : "");
    } else if (count == 5 && !strcmp(cmd, "LINK")) {
        ok = link_ports(p, gateway_profile_port(&draft, arg[3]), arg[4]);
    } else if (count >= 3 && !strcmp(cmd, "MON")) {
        unsigned mask = 0;
        bool monitor_ok = true;
        if (count == 3 && !strcmp(arg[2], "ALL")) { mask = ALL_PORTS; }
        else if (count != 3 || strcmp(arg[2], "OFF")) {
            for (size_t i = 2; i < count; ++i) {
                int selected = gateway_profile_port(&draft, arg[i]);
                if (selected < 0) { monitor_ok = false; break; }
                mask |= 1U << selected;
            }
        }
        if (monitor_ok) {
            atomic_store(&capture_mask, 0);
            uint32_t session = atomic_fetch_add(&capture_session, 1) + 1;
            printf("HXGW MON %" PRIu32 " %02x\n", session, mask);
            atomic_store(&capture_mask, mask);
            return;
        }
    }
    printf("HXGW %s %s\n", cmd, ok ? "OK" : "REFUSED");
}
