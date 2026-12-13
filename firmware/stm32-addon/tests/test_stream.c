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
    stream_packet_t p = {.kind=STREAM_SUB, .cookie=22, .filter={.ports=1, .format=2}};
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
    hexcan_stream_generation(13);
    transmit(&clients[1], PAIR_ROLE_DEBUG);
    assert(clients[1].dropped == 2);
    now += LEASE_US;
    inject(PAIR_ROLE_DEBUG, p);
    assert(now >= clients[1].expires);
    assert(hexcan_stream_start(PAIR_ROLE_DEBUG));
    assert(!hexcan_stream_command("CAN SUB 40 ANY 0 0"));
    assert(!hexcan_stream_command("CAN SUB 01 STD 800 0"));
    assert(hexcan_stream_command("CAN SUB 01 EXT 0 0"));
    wanted.cookie = 22;
    renewal = now + RENEW_US;
    p.kind = STREAM_CHALLENGE;
    inject(PAIR_ROLE_CONTROLLER, p);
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
    now += MAX_AGE_US+1;
    assert(!hexcan_stream_next(&sample));
    assert(hexcan_stream_command("CAN OFF"));
    sent.sample.sequence++;
    inject(PAIR_ROLE_CONTROLLER, sent);
    assert(!received->count);
}
