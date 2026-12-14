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
    uint32_t sequence, dropped;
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
static uint32_t last_sequence;
static bool changed;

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
        uint64_t cookie = c->active.cookie, challenge = c->active.challenge;
        portEXIT_CRITICAL(&lock);
        if (!match) { continue; }
        stream_packet_t p = {.kind = STREAM_DATA, .cookie = cookie, .challenge = challenge,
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
        if (p.kind == STREAM_SUB) {
            p.kind = STREAM_CHALLENGE;
            p.challenge = nonce();
            c->pending = p;
            c->pending_until = now + CHALLENGE_US;
            reply(source, &p);
        } else if (now < c->pending_until && p.cookie == c->pending.cookie &&
                   p.challenge == c->pending.challenge && same_filter(p.filter, c->pending.filter)) {
            c->pending_until = 0;
            portENTER_CRITICAL(&lock);
            c->active = p;
            c->expires = p.filter.ports ? now + LEASE_US : 0;
            portEXIT_CRITICAL(&lock);
        }
        return;
    }
    if (p.kind == STREAM_CHALLENGE) {
        portENTER_CRITICAL(&lock);
        bool current = p.cookie == wanted.cookie && same_filter(p.filter, wanted.filter) &&
                       now < renewal && now >= renewal - RENEW_US && now - (renewal - RENEW_US) < CHALLENGE_US;
        if (current) {
            /* A lost confirm must not invalidate the previous live subscription. */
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
        accepted = candidate;
        accepted_until = candidate_until;
        candidate_until = 0;
        last_sequence = 0;
    }
    bool live = now < accepted_until && p.cookie == accepted.cookie && p.challenge == accepted.challenge &&
                p.sample.sequence > last_sequence && stream_matches(accepted.filter, &p.sample.frame);
    if (live) { last_sequence = p.sample.sequence; }
    portEXIT_CRITICAL(&lock);
    if (live) {
        p.sample.received_us = stamp;
        if (xQueueSend(received, &p, 0) != pdTRUE) { atomic_fetch_add(&local_dropped, 1); }
    }
}

bool hexcan_stream_next(hexcan_sample_t *sample)
{
    stream_packet_t packet;
    if (!sample || !received || xQueueReceive(received, &packet, 0) != pdTRUE) { return false; }
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool current = now < accepted_until && packet.cookie == accepted.cookie &&
                   packet.challenge == accepted.challenge && now - packet.sample.received_us <= MAX_AGE_US;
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
    if (xQueueReceive(c->queue, &packet, 0) != pdTRUE) { return; }
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool current = now < c->expires && packet.cookie == c->active.cookie && packet.challenge == c->active.challenge &&
                   packet.sample.generation == active_generation && now - packet.sample.received_us <= MAX_AGE_US;
    if (current) {
        packet.challenge = c->active.challenge;
        packet.sample.sequence = ++c->sequence;
        packet.sample.dropped = c->dropped;
    } else { ++c->dropped; }
    portEXIT_CRITICAL(&lock);
    if (current && !hexcan_stream_send(target, &packet)) {
        portENTER_CRITICAL(&lock);
        ++c->dropped;
        portEXIT_CRITICAL(&lock);
    }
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
                wanted.cookie = cookie;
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
