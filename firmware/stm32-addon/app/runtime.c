#include "runtime.h"
#include "addon_io.h"
#ifdef HEXCAN_PARK_POWER
#include "hexcan_slot_power.h"
#endif
#ifdef HEXCAN_GATEWAY
#include "gateway.h"
#include "addon_gateway_io.h"
#endif
#ifdef HEXCAN_STM_RELEASE
#include "identity.h"
#endif

#define HOST_LEASE_MS 300U
#ifndef HEXCAN_TX_RULES_FILE
#define HEXCAN_TX_RULES_FILE "bench_tx_rules.inc"
#endif

typedef struct {
    uint8_t bus;
    bool extended;
    uint32_t id;
    uint8_t dlc;
    uint32_t interval_ms;
} tx_rule_t;

static const tx_rule_t rules[] = {
#include HEXCAN_TX_RULES_FILE
};
#define RULE_COUNT (sizeof(rules) / sizeof(rules[0]))
static uint32_t last_tx[RULE_COUNT];
static bool has_sent[RULE_COUNT];

static uint8_t get_modes(void *unused)
{
    (void)unused;
    return addon_io_modes();
}

static uint8_t set_modes(void *unused, uint8_t mask)
{
    (void)unused;
    return addon_io_set_modes(mask) ? HEXCAN_SLOT_OK : HEXCAN_SLOT_REFUSED;
}

static uint8_t queue_tx(void *unused, const canview_wire_can_record_t *r)
{
    (void)unused;
    if (!r || r->bus_id > 2 || r->flags > 1 || r->dlc > 8 ||
        !(addon_io_modes() & (1U << r->bus_id))) { return HEXCAN_SLOT_REFUSED; }
    for (size_t i = 0; i < RULE_COUNT; ++i) {
        const tx_rule_t *rule = &rules[i];
        if (rule->bus != r->bus_id || rule->id != r->can_id || rule->extended != (r->flags == 1) ||
            rule->dlc != r->dlc) { continue; }
        uint32_t now = addon_io_now_ms();
        if (has_sent[i] && (uint32_t)(now - last_tx[i]) < rule->interval_ms) {
            return HEXCAN_SLOT_BUSY;
        }
        if (!addon_io_send(r)) { return HEXCAN_SLOT_REFUSED; }
        last_tx[i] = now;
        has_sent[i] = true;
        return HEXCAN_SLOT_QUEUED;
    }
    return HEXCAN_SLOT_REFUSED;
}

void addon_runtime_run(void)
{
#ifdef HEXCAN_GATEWAY
    static hexcan_gw_cache_t gw_cache;
    /* sent == size gates all response encoders, so only one output is live. */
    static uint8_t result[HEXCAN_GW_PACKET];
#else
    static uint8_t result[HEXCAN_SLOT_PACKET];
#endif
    static hexcan_slot_queue_t queue;
    static canview_uart_stream_t parser;
    static hexcan_slot_response_t reply;
    const hexcan_slot_ops_t ops = {.get_mask=get_modes, .set_mask=set_modes, .queue_tx=queue_tx};
    const uint8_t *out = NULL;
    size_t sent = 0, size = 0;
    bool discard = false, live = false, leased = false;
    uint32_t last_poll = 0, last_control = 0, seed = 0;
    if (!addon_io_start() || canview_uart_stream_reset(&parser) != CANVIEW_OK) {
        addon_io_stop();
        return;
    }
    const bool seeded = addon_io_seed(&seed);
    if (seeded) { hexcan_slot_control_init(&reply, seed); }
#ifdef HEXCAN_PARK_POWER
    bool was_running=false;
#endif
    while (addon_io_service()) {
        uint32_t now = addon_io_now_ms();
#ifdef HEXCAN_PARK_POWER
        bool running=addon_io_power_running();
        if (was_running && !running) {
            live=leased=false;
            hexcan_slot_control_expire(&reply);
            queue=(hexcan_slot_queue_t){0};
            addon_gateway_power_lost();
            /* The board discards pending SPI data at the next transfer. */
        }
        was_running=running;
        if (running) {
#endif
        if ((live && (uint32_t)(now - last_poll) >= HOST_LEASE_MS) ||
            (leased && (uint32_t)(now - last_control) >= HOST_LEASE_MS)) {
            live = false;
            leased = false;
            hexcan_slot_control_expire(&reply);
#ifdef HEXCAN_GATEWAY
            if (addon_gateway_active() && !addon_gateway_timeout()) { break; }
#endif
            if (!addon_io_set_modes(0)) { break; }
        }
#ifdef HEXCAN_GATEWAY
        bool gateway_was_active=addon_gateway_active();
        if (!addon_gateway_service(now)) { break; }
        if (gateway_was_active && !addon_gateway_active()) {
            live=leased=false; hexcan_slot_control_expire(&reply);
        }
        if (!addon_gateway_observing()) { addon_io_capture(NULL); }
#else
        addon_io_capture(&queue);
#endif
#ifdef HEXCAN_PARK_POWER
        }
#endif
        for (uint8_t i = 0; i < 16; ++i) {
            int32_t byte = addon_io_read();
            if (byte == -1) { break; }
            if (byte < 0) {
                (void)canview_uart_stream_reset(&parser);
                discard = true;
                live = false;
                leased = false;
                hexcan_slot_control_expire(&reply);
#ifdef HEXCAN_GATEWAY
                if (addon_gateway_active() && !addon_gateway_stop()) { addon_io_stop(); return; }
#endif
#ifdef HEXCAN_PARK_POWER
                if (!addon_io_power_running()) { continue; }
#endif
                if (!addon_io_set_modes(0)) { addon_io_stop(); return; }
            } else if (discard) {
                if (!byte) { discard = false; }
            } else {
                canview_wire_view_t view;
                if (canview_uart_stream_feed(&parser, (uint8_t)byte, &view) != CANVIEW_OK ||
                    sent != size) { continue; }
#ifdef HEXCAN_PARK_POWER
                if (hexcan_power_message(&view,false)) {
                    uint8_t op=view.payload[0];
                    bool accepted=true;
                    if (op==HEXCAN_POWER_PARK) {
                        live=leased=false;
                        hexcan_slot_control_expire(&reply);
                        accepted=(!addon_gateway_observing() || addon_gateway_stop()) && addon_io_power_park();
                    } else if (op==HEXCAN_POWER_RESUME) {
                        accepted=addon_io_power_resume();
                    }
                    uint8_t flags=addon_io_power_status() | (accepted ? HEXCAN_POWER_ACCEPTED : 0);
                    size=hexcan_power_packet(true,view.header.sequence,op,flags,result);
                    out=result;
                    sent=0;
                    continue;
                }
                if (!addon_io_power_running()) { continue; }
#endif
#ifdef HEXCAN_STM_RELEASE
                if (seeded) {
                    static uint8_t identity[HEXCAN_STM_INFO_PACKET];
                    size_t bytes=addon_identity_reply(&view,identity);
                    if (bytes) { out=identity; size=bytes; sent=0; continue; }
                }
#endif
                if (view.header.message_type == HEXCAN_SLOT_POLL) {
                    bool fresh = view.header.sequence != reply.token;
                    size = hexcan_slot_reply(&queue, addon_io_loopback(), &view, &reply);
                    out = reply.bytes;
#ifdef HEXCAN_PARK_POWER
                    if (size) { addon_io_power_host_poll(); }
#endif
                    if (size && fresh) {
                        live = reply.control_armed;
                        last_poll = now;
                        if (!live && leased) {
                            leased = false;
                            if (!addon_io_set_modes(0)) { addon_io_stop(); return; }
                        }
                    }
#ifdef HEXCAN_GATEWAY
                } else if (view.header.message_type == HEXCAN_HEALTH_REQUEST) {
                    hexcan_slot_health_t health;
                    addon_gateway_health(&health);
                    size = live ? hexcan_health_reply(&view, reply.token, reply.sequence, &health, result) : 0;
                    out = result;
                } else if (view.header.message_type == HEXCAN_IDS_REQUEST) {
                    size = live ? hexcan_ids_reply(&view, reply.token, reply.sequence, seed, addon_io_ids(), result) : 0;
                    out = result;
                } else if (view.header.message_type==HEXCAN_GW_REQUEST) {
                    size=live && !reply.request_size ? hexcan_gw_reply(&gw_cache,reply.token,reply.sequence,
                        &view,addon_gateway_command,NULL,result) : 0;
                    if (size && addon_gateway_active()) { leased=false; }
                    out=result;
                } else if (addon_gateway_active() || (gw_cache.token==reply.token && gw_cache.sequence==reply.sequence)) {
                    size=0; /* A legacy command cannot share a consumed v2 ticket. */
#endif
                } else {
#ifdef HEXCAN_GATEWAY
                    if (view.header.message_type==HEXCAN_SLOT_CONTROL && addon_gateway_observing() &&
                        !addon_gateway_legacy()) { addon_io_stop(); return; }
#endif
                    bool fresh = reply.request_size == 0;
                    size = live ? hexcan_slot_control_reply(&reply, &view, &ops, result) : 0;
                    out = result;
                    if (size && fresh) {
                        leased = reply.result.rw_mask != 0;
                        if (reply.result.status == HEXCAN_SLOT_OK ||
                            reply.result.status == HEXCAN_SLOT_QUEUED) { last_control = now; }
                    }
                }
                sent = 0;
            }
        }
        while (sent < size && addon_io_write(out[sent])) { ++sent; }
        addon_io_watchdog_progress();
        if (sent == size) { addon_io_idle(); }
    }
    addon_io_stop();
}
