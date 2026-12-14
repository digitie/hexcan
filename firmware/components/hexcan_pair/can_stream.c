#include "stream_internal.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "hexcan_watchdog.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { LEASE_US = 5000000, RENEW_US = 2000000, CHALLENGE_US = 500000, MAX_AGE_US = 200000 };
typedef struct {
    stream_packet_t pending, active;
    int64_t pending_until, expires;
    uint32_t sequence, dropped, epoch;
    stream_packet_t inflight;
    uint32_t inflight_epoch;
    int64_t retry_at;
    unsigned attempts;
    bool ack_capable, pending_ack;
    QueueHandle_t queue;
} subscriber_t;

static subscriber_t clients[2];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static pair_role_t local;
static atomic_bool started;
static uint32_t active_generation;
typedef struct { pair_role_t target; stream_packet_t packet; } control_t;
static QueueHandle_t received, control;

static void reply(pair_role_t target, const stream_packet_t *packet)
{
    control_t item = {.target = target, .packet = *packet};
    (void)xQueueSend(control, &item, 0);
}
static stream_packet_t wanted, accepted, candidate;
static int64_t candidate_until;
static atomic_uint local_dropped;
static int64_t renewal, accepted_until;
static uint32_t last_sequence, subscription_epoch;
static bool changed, reliable_peer;

/* Called under lock. A lost renewal must never downgrade a known peer. */
static uint8_t subscription_kind(void)
{
    return !reliable_peer && wanted.cookie && wanted.kind == STREAM_RELIABLE_SUB ?
           STREAM_SUB : STREAM_RELIABLE_SUB;
}

static uint64_t nonce(void)
{
    uint64_t n;
    do { esp_fill_random(&n, sizeof(n)); } while (!n);
    return n;
}

static bool same_filter(hexcan_subscription_t a, hexcan_subscription_t b)
{
    return a.ports == b.ports && a.format == b.format && a.id == b.id && a.mask == b.mask;
}

bool hexcan_stream_subscribe(hexcan_subscription_t filter)
{
    if (!atomic_load(&started) || !received || !stream_valid_filter(filter)) { return false; }
    portENTER_CRITICAL(&lock);
    ++subscription_epoch;
    reliable_peer = false;
    wanted = (stream_packet_t){.kind = STREAM_SUB, .filter = filter};
    candidate_until = accepted_until = renewal = 0;
    changed = true;
    portEXIT_CRITICAL(&lock);
    return true;
}

static bool hex_value(const char *s, uint32_t *value)
{
    if (!*s || strlen(s) > 8) { return false; }
    *value = 0;
    for (; *s; ++s) {
        const char *digits = "0123456789abcdef";
        const char *digit = strchr(digits, *s >= 'A' && *s <= 'F' ? *s + 32 : *s);
        if (!digit) { return false; }
        *value = (*value << 4) | (uint32_t)(digit - digits);
    }
    return true;
}

bool hexcan_stream_command(const char *line)
{
    if (!line) { return false; }
    if (!strcmp(line, "CAN OFF")) { return hexcan_stream_subscribe((hexcan_subscription_t){0}); }
    char ports[4], kind[5], id[10], mask[10], extra;
    if (sscanf(line, "CAN SUB %3s %4s %9s %9s %c", ports, kind, id, mask, &extra) != 4) { return false; }
    uint32_t bits;
    hexcan_subscription_t f = {0};
    if (!strcmp(kind, "STD")) { f.format = 1; }
    else if (!strcmp(kind, "EXT")) { f.format = 2; }
    else if (strcmp(kind, "ANY")) { return false; }
    if (strlen(ports) > 2 || !hex_value(ports, &bits) || !bits || !hex_value(id, &f.id) || !hex_value(mask, &f.mask)) { return false; }
    f.ports = bits;
    return hexcan_stream_subscribe(f);
}

void hexcan_stream_generation(uint32_t generation)
{
    portENTER_CRITICAL(&lock);
    active_generation = generation;
    portEXIT_CRITICAL(&lock);
}

void hexcan_stream_publish(uint32_t generation, const hexcan_gw_frame_t *frame)
{
    if (!atomic_load(&started) || local != PAIR_ROLE_CONTROLLER || !generation || !hexcan_gw_frame_valid(frame)) { return; }
    int64_t now = esp_timer_get_time();
    for (unsigned i = 0; i < 2; ++i) {
        subscriber_t *c = &clients[i];
        portENTER_CRITICAL(&lock);
        bool match = generation == active_generation && now < c->expires && stream_matches(c->active.filter, frame);
        uint32_t epoch = c->epoch;
        portEXIT_CRITICAL(&lock);
        if (!match) { continue; }
        stream_packet_t p = {.kind = STREAM_DATA, .cookie = epoch,
            .sample = {.frame = *frame, .generation = generation, .received_us = now}};
        if (xQueueSend(c->queue, &p, 0) != pdTRUE) {
            portENTER_CRITICAL(&lock);
            ++c->dropped;
            portEXIT_CRITICAL(&lock);
        }
    }
}

void hexcan_stream_input(pair_role_t source, const uint8_t *data, size_t size, int64_t stamp)
{
    stream_packet_t p;
    if (!stream_decode(local, source, data, size, &p)) { return; }
    int64_t now = esp_timer_get_time();
    if (now < stamp || now - stamp > MAX_AGE_US) { return; }
    if (local == PAIR_ROLE_CONTROLLER) {
        subscriber_t *c = &clients[source - PAIR_ROLE_DISPLAY];
        if (p.kind == STREAM_ACK) {
            portENTER_CRITICAL(&lock);
            if (c->ack_capable && now < c->expires && c->epoch == c->inflight_epoch &&
                p.cookie == c->inflight.cookie && p.challenge == c->inflight.challenge &&
                p.sample.sequence == c->inflight.sample.sequence) {
                c->attempts = 0;
            }
            portEXIT_CRITICAL(&lock);
        } else if (p.kind == STREAM_SUB || p.kind == STREAM_RELIABLE_SUB) {
            c->pending_ack = p.kind == STREAM_RELIABLE_SUB;
            bool resume = c->pending_ack && now < c->expires && p.cookie == c->active.challenge &&
                          same_filter(p.filter, c->active.filter);
            p.kind = resume ? STREAM_RESUME : STREAM_CHALLENGE;
            p.challenge = nonce();
            c->pending = p;
            c->pending_until = now + CHALLENGE_US;
            reply(source, &p);
        } else if (now < c->pending_until && p.cookie == c->pending.cookie &&
                   p.challenge == c->pending.challenge && same_filter(p.filter, c->pending.filter)) {
            c->pending_until = 0;
            portENTER_CRITICAL(&lock);
            /* Queue tags survive only uninterrupted, identical renewals. */
            if (now >= c->expires || c->pending.kind != STREAM_RESUME) { ++c->epoch; }
            c->ack_capable = c->pending_ack;
            c->active = p;
            c->expires = p.filter.ports ? now + LEASE_US : 0;
            portEXIT_CRITICAL(&lock);
        }
        return;
    }
    if (p.kind == STREAM_CHALLENGE || p.kind == STREAM_RESUME) {
        portENTER_CRITICAL(&lock);
        bool current = p.cookie == wanted.cookie && same_filter(p.filter, wanted.filter) &&
                       now < renewal && now >= renewal - RENEW_US && now - (renewal - RENEW_US) < CHALLENGE_US;
        if (current) {
            /* A lost confirm must not invalidate the previous live subscription. */
            if (wanted.kind == STREAM_RELIABLE_SUB) { reliable_peer = true; }
            candidate = p;
            candidate_until = p.filter.ports ? now + LEASE_US : 0;
            wanted.cookie = 0;
        }
        portEXIT_CRITICAL(&lock);
        if (current) {
            p.kind = STREAM_CONFIRM;
            reply(source, &p);
        }
        return;
    }
    portENTER_CRITICAL(&lock);
    if (now < candidate_until && p.cookie == candidate.cookie && p.challenge == candidate.challenge &&
        stream_matches(candidate.filter, &p.sample.frame)) {
        if (candidate.kind != STREAM_RESUME || now >= accepted_until || p.cookie != accepted.challenge) {
            ++subscription_epoch;
            last_sequence = 0;
        }
        accepted = candidate;
        accepted_until = candidate_until;
        candidate_until = 0;
    }
    uint32_t delta = p.sample.sequence - last_sequence;
    bool live = now < accepted_until && p.cookie == accepted.cookie && p.challenge == accepted.challenge &&
                stream_matches(accepted.filter, &p.sample.frame);
    bool duplicate = live && !delta;
    bool fresh = live && !duplicate && (!last_sequence || delta < 0x80000000U);
    uint32_t epoch = subscription_epoch;
    portEXIT_CRITICAL(&lock);
    if (!fresh && !duplicate) { return; }
    stream_packet_t ack = {.kind=STREAM_ACK, .cookie=p.cookie, .challenge=p.challenge};
    ack.sample.sequence = p.sample.sequence;
    if (fresh) {
        p.cookie = epoch;
        p.sample.received_us = stamp;
        if (xQueueSend(received, &p, 0) != pdTRUE) {
            atomic_fetch_add(&local_dropped, 1);
            return;
        }
        /* Only the authenticated receive worker advances the sequence. */
        portENTER_CRITICAL(&lock);
        if (epoch == subscription_epoch) { last_sequence = p.sample.sequence; }
        portEXIT_CRITICAL(&lock);
    }
    reply(source, &ack);
}

bool hexcan_stream_next(hexcan_sample_t *sample)
{
    stream_packet_t packet;
    if (!sample || !received || xQueueReceive(received, &packet, 0) != pdTRUE) { return false; }
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool current = now < accepted_until && packet.cookie == subscription_epoch && now - packet.sample.received_us <= MAX_AGE_US;
    portEXIT_CRITICAL(&lock);
    if (current) {
        *sample = packet.sample;
        sample->local_dropped = atomic_load(&local_dropped);
    } else { atomic_fetch_add(&local_dropped, 1); }
    return current;
}

static void transmit(subscriber_t *c, pair_role_t target)
{
    stream_packet_t packet;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    if (c->attempts && (c->epoch != c->inflight_epoch || now >= c->expires ||
        c->inflight.sample.generation != active_generation ||
        now - c->inflight.sample.received_us > MAX_AGE_US ||
        (now >= c->retry_at && c->attempts >= 3))) {
        ++c->dropped;
        c->attempts = 0;
    }
    if (c->attempts) {
        if (now < c->retry_at) { portEXIT_CRITICAL(&lock); return; }
        packet = c->inflight;
    } else {
        portEXIT_CRITICAL(&lock);
        if (xQueueReceive(c->queue, &packet, 0) != pdTRUE) { return; }
        portENTER_CRITICAL(&lock);
        if (now >= c->expires || packet.cookie != c->epoch ||
            packet.sample.generation != active_generation || now - packet.sample.received_us > MAX_AGE_US) {
            ++c->dropped;
            portEXIT_CRITICAL(&lock);
            return;
        }
        if (!++c->sequence) { ++c->sequence; }
        packet.sample.sequence = c->sequence;
        packet.sample.dropped = c->dropped;
    }
    packet.cookie = c->active.cookie;
    packet.challenge = c->active.challenge;
    c->inflight = packet;
    c->inflight_epoch = c->epoch;
    c->retry_at = now + 45000;
    ++c->attempts;
    portEXIT_CRITICAL(&lock);
    bool sent = hexcan_stream_send(target, &packet);
    portENTER_CRITICAL(&lock);
    /* Legacy SUB has no application ACK. Reliable SUB covers the first sample. */
    if (sent && !c->ack_capable) { c->attempts = 0; }
    portEXIT_CRITICAL(&lock);
}

static void stream_worker(void *unused)
{
    (void)unused;
    unsigned first = 0;
    hexcan_watchdog_subscribe();
    for (;;) {
        control_t item;
        if (xQueueReceive(control, &item, 0) == pdTRUE) {
            (void)hexcan_stream_send(item.target, &item.packet);
        }
        if (local == PAIR_ROLE_CONTROLLER) {
            for (unsigned j = 0; j < 2; ++j) {
                unsigned i = first ^ j;
                transmit(&clients[i], i ? PAIR_ROLE_DEBUG : PAIR_ROLE_DISPLAY);
            }
            first ^= 1;
        } else {
            int64_t now = esp_timer_get_time();
            portENTER_CRITICAL(&lock);
            bool due = changed || (wanted.filter.ports && now >= renewal);
            portEXIT_CRITICAL(&lock);
            if (due) {
                uint64_t cookie = nonce();
                portENTER_CRITICAL(&lock);
                /* Chain only a live renewal to the last authenticated challenge.
                 * Explicit SUB (even with the same filter) always uses a fresh nonce. */
                /* A legacy Controller ignores the new request. Try plain SUB
                 * after a missed challenge, then probe again next renewal. */
                wanted.kind = subscription_kind();
                wanted.cookie = !changed && now < accepted_until ? accepted.challenge : cookie;
                changed = false;
                renewal = now + RENEW_US;
                stream_packet_t request = wanted;
                portEXIT_CRITICAL(&lock);
                (void)hexcan_stream_send(PAIR_ROLE_CONTROLLER, &request);
            }
        }
        hexcan_watchdog_feed();
        vTaskDelay(pdMS_TO_TICKS(25) + 1);
    }
}

bool hexcan_stream_start(pair_role_t role)
{
    if (role == PAIR_ROLE_LEGACY) { return true; }
    local = role;
    control = xQueueCreate(4, sizeof(control_t));
    if (!control) { return false; }
    if (local == PAIR_ROLE_CONTROLLER) {
        for (unsigned i = 0; i < 2; ++i) {
            clients[i].queue = xQueueCreate(6, sizeof(stream_packet_t));
            if (!clients[i].queue) { return false; }
        }
    } else {
        received = xQueueCreate(8, sizeof(stream_packet_t));
        if (!received) { return false; }
    }
    if (xTaskCreate(stream_worker, "can-stream", 4096, NULL, 2, NULL) != pdPASS) { return false; }
    atomic_store(&started, true);
    return true;
}
