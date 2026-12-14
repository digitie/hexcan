#include "stream_internal.h"
#include <assert.h>
#include <string.h>
#include <stdlib.h>

static int64_t now = 100;
static int64_t esp_timer_get_time(void) { return now; }
static void esp_fill_random(void *p, size_t n) { memset(p, 7, n); }
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
#define vTaskDelay(x) ((void)(x))
#define hexcan_watchdog_subscribe() ((void)0)
#define hexcan_watchdog_feed() ((void)0)
#define xTaskCreate(fn, ...) ((void)fn, 1)
typedef struct { size_t width, max, count; unsigned char bytes[2048]; } queue_t;
typedef queue_t *QueueHandle_t;
static queue_t queues[5];
static QueueHandle_t xQueueCreate(size_t n, size_t w)
{
    static unsigned i;
    assert(i < 5 && n*w <= sizeof(queues[0].bytes));
    queues[i] = (queue_t){.width=w, .max=n};
    return &queues[i++];
}
static int xQueueSend(queue_t *q, const void *p, int wait)
{
    assert(!wait);
    if (q->count == q->max) { return 0; }
    memcpy(q->bytes + q->count++ * q->width, p, q->width);
    return 1;
}
static int xQueueReceive(queue_t *q, void *p, int wait)
{
    assert(!wait);
    if (!q->count) { return 0; }
    memcpy(p, q->bytes, q->width);
    memmove(q->bytes, q->bytes + q->width, --q->count * q->width);
    return 1;
}
#include "can_stream.c"
static stream_packet_t sent;
bool hexcan_stream_send(pair_role_t peer, const stream_packet_t *packet)
{
    assert(peer == PAIR_ROLE_DEBUG);
    sent = *packet;
    return true;
}
static void inject(pair_role_t source, stream_packet_t p)
{
    uint8_t data[STREAM_MAX];
    size_t n = stream_encode(&p, data);
    assert(n);
    hexcan_stream_input(source, data, n, now);
}
int main(void)
{
    assert(hexcan_stream_start(PAIR_ROLE_CONTROLLER));
    hexcan_stream_generation(12);
    stream_packet_t p = {.kind=STREAM_RELIABLE_SUB, .cookie=22, .filter={.ports=1, .format=2}};
    inject(PAIR_ROLE_DEBUG, p);
    control_t reply_packet;
    assert(xQueueReceive(control, &reply_packet, 0));
    p = reply_packet.packet;
    assert(p.kind == STREAM_CHALLENGE && p.challenge);
    p.kind = STREAM_CONFIRM;
    p.challenge++;
    inject(PAIR_ROLE_DEBUG, p);
    assert(!clients[1].expires);
    p.challenge--;
    inject(PAIR_ROLE_DEBUG, p);
    assert(clients[1].expires);
    hexcan_gw_frame_t f = {.id=0xffff, .len=64, .flags=HEXCAN_GW_FD|HEXCAN_GW_IDE};
    f.data[63] = 99;
    hexcan_stream_publish(11, &f);
    assert(!clients[1].queue->count);
    for (int i=0; i<7; i++) { hexcan_stream_publish(12, &f); }
    assert(!clients[0].queue->count && clients[1].dropped == 1);
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(sent.sample.sequence == 1 && sent.sample.dropped == 1);
    /* An identical renewal must not invalidate already queued frames. */
    stream_packet_t original = sent;
    assert(clients[1].attempts == 1);
    now += 50000;
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(sent.sample.sequence == 1 && clients[1].attempts == 2);
    stream_packet_t ack = {.kind=STREAM_ACK, .cookie=p.cookie, .challenge=p.challenge};
    ack.sample.sequence = 1;
    inject(PAIR_ROLE_DEBUG, ack);
    assert(clients[1].ack_capable);
    uint8_t wire[STREAM_MAX];
    assert(stream_encode(&ack, wire) == STREAM_HEADER);
    stream_packet_t decoded;
    assert(!stream_decode(PAIR_ROLE_DEBUG, PAIR_ROLE_CONTROLLER, wire, STREAM_HEADER, &decoded));
    wire[31] = 1;
    assert(!stream_decode(PAIR_ROLE_CONTROLLER, PAIR_ROLE_DEBUG, wire, STREAM_HEADER, &decoded));
    stream_packet_t next = {.kind=STREAM_RELIABLE_SUB, .cookie=p.challenge, .filter=p.filter};
    inject(PAIR_ROLE_DEBUG, next);
    assert(xQueueReceive(control, &reply_packet, 0));
    next = reply_packet.packet;
    assert(next.kind == STREAM_RESUME);
    next.kind = STREAM_CONFIRM;
    inject(PAIR_ROLE_DEBUG, next);
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(sent.cookie == p.challenge && sent.sample.sequence == 2 && clients[1].dropped == 1);
    inject(PAIR_ROLE_DISPLAY, ack);
    assert(clients[1].attempts == 1);
    now += 50000;
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(sent.sample.sequence == 2 && clients[1].attempts == 2);
    ack.cookie = sent.cookie;
    ack.challenge = sent.challenge;
    ack.sample.sequence = 2;
    inject(PAIR_ROLE_DEBUG, ack);
    assert(!clients[1].attempts);
    next = (stream_packet_t){.kind=STREAM_RELIABLE_SUB, .cookie=24, .filter=p.filter};
    inject(PAIR_ROLE_DEBUG, next);
    assert(xQueueReceive(control, &reply_packet, 0));
    next = reply_packet.packet;
    next.kind = STREAM_CONFIRM;
    inject(PAIR_ROLE_DEBUG, next);
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(sent.cookie == p.challenge && clients[1].dropped == 2);
    sent = original;
    hexcan_stream_generation(13);
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(clients[1].dropped == 3);
    now += LEASE_US;
    inject(PAIR_ROLE_DEBUG, p);
    assert(now >= clients[1].expires);
    assert(hexcan_stream_start(PAIR_ROLE_DEBUG));
    assert(!hexcan_stream_command("CAN SUB 40 ANY 0 0"));
    assert(!hexcan_stream_command("CAN SUB 01 STD 800 0"));
    assert(hexcan_stream_command("CAN SUB 01 EXT 0 0"));
    wanted.kind = subscription_kind();
    assert(wanted.kind == STREAM_RELIABLE_SUB);
    wanted.cookie = 22;
    assert(subscription_kind() == STREAM_SUB); /* unanswered first probe */
    renewal = now + RENEW_US;
    p.kind = STREAM_CHALLENGE;
    inject(PAIR_ROLE_CONTROLLER, p);
    assert(reliable_peer);
    wanted.cookie = 88; /* lost renewal response */
    assert(subscription_kind() == STREAM_RELIABLE_SUB);
    wanted.cookie = 0;
    uint8_t bytes[STREAM_MAX];
    assert(stream_encode(&sent, bytes) == STREAM_MAX);
    for (int i=0; i<STREAM_MAX; ++i) {
        assert(!stream_decode(local, PAIR_ROLE_CONTROLLER, bytes, i, &p));
    }
    inject(PAIR_ROLE_DISPLAY, sent);
    assert(!received->count);
    inject(PAIR_ROLE_CONTROLLER, sent);
    inject(PAIR_ROLE_CONTROLLER, sent);
    hexcan_sample_t sample;
    assert(hexcan_stream_next(&sample) && sample.frame.data[63] == 99);
    assert(!hexcan_stream_next(&sample));
    /* Renewal CONFIRM lost: previous DATA must still arrive. */
    wanted.cookie = ++p.cookie;
    inject(PAIR_ROLE_CONTROLLER, p);
    sent.sample.sequence++;
    inject(PAIR_ROLE_CONTROLLER, sent);
    assert(hexcan_stream_next(&sample));
    sent.sample.sequence++;
    inject(PAIR_ROLE_CONTROLLER, sent);
    /* A restarted Controller does not authorize resumption, even when the
     * receiver offered its old challenge. Its lower sequence must be accepted. */
    wanted.cookie = p.cookie = accepted.challenge;
    ++p.challenge;
    inject(PAIR_ROLE_CONTROLLER, p);
    sent.cookie = p.cookie;
    sent.challenge = p.challenge;
    sent.sample.sequence = 1;
    inject(PAIR_ROLE_CONTROLLER, sent);
    assert(!hexcan_stream_next(&sample)); /* old queued sequence 3 */
    assert(hexcan_stream_next(&sample) && sample.sequence == 1);
    sent.sample.sequence = 2;
    inject(PAIR_ROLE_CONTROLLER, sent);
    p.kind = STREAM_RESUME;
    wanted.cookie = p.cookie = accepted.challenge;
    ++p.challenge;
    inject(PAIR_ROLE_CONTROLLER, p);
    sent.cookie = p.cookie;
    sent.challenge = p.challenge;
    inject(PAIR_ROLE_CONTROLLER, sent); /* repeated DATA after ACK loss */
    assert(hexcan_stream_next(&sample) && sample.sequence == 2);
    assert(!hexcan_stream_next(&sample));
    last_sequence = UINT32_MAX - 1;
    sent.cookie = p.cookie;
    sent.challenge = p.challenge;
    sent.sample.sequence = UINT32_MAX;
    inject(PAIR_ROLE_CONTROLLER, sent);
    sent.sample.sequence = 1;
    inject(PAIR_ROLE_CONTROLLER, sent);
    sent.sample.sequence = UINT32_MAX;
    inject(PAIR_ROLE_CONTROLLER, sent);
    assert(hexcan_stream_next(&sample) && sample.sequence == UINT32_MAX);
    assert(hexcan_stream_next(&sample) && sample.sequence == 1);
    assert(!hexcan_stream_next(&sample));
    sent.sample.sequence = 2;
    inject(PAIR_ROLE_CONTROLLER, sent);
    now += MAX_AGE_US+1;
    assert(!hexcan_stream_next(&sample));
    assert(hexcan_stream_command("CAN OFF"));
    sent.sample.sequence++;
    inject(PAIR_ROLE_CONTROLLER, sent);
    assert(!received->count);
}
