#include "addon_io.h"
#include "addon_gateway_io.h"
#include "gateway.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

bool peer_gateway_service(uint32_t now);
void peer_gateway_command(void *context, const hexcan_gw_request_t *request, hexcan_gw_result_t *out);

enum { DURATION_MS = 1000, PORTS = HEXCAN_GW_SLOT_PORTS };
typedef struct {
    uint8_t modes, pending;
    bool error;
    hexcan_gw_frame_t input[PORTS];
    unsigned local, remote, observed, max_delay, last_sequence;
} board_t;
static board_t boards[2];
static unsigned selected;
static uint32_t now, generation;

uint32_t addon_io_now_ms(void) { return now; }
uint8_t addon_io_modes(void) { return boards[selected].modes; }
bool addon_io_set_modes(uint8_t mask) { boards[selected].modes = mask; return true; }
uint32_t addon_io_gateway_tx_lost(uint8_t port) { (void)port; return 0; }
bool addon_io_retime(uint8_t port, const addon_timing_t *timing)
{
    assert(port < PORTS && timing && !addon_io_modes());
    return true;
}
bool addon_io_gateway_barrier(uint32_t lost[PORTS])
{
    memset(lost, 0, sizeof(uint32_t) * PORTS);
    boards[selected].pending = 0;
    return addon_io_set_modes(0);
}
bool addon_io_gateway_receive(uint8_t port, hexcan_gw_frame_t *frame, uint32_t *lost, bool *error)
{
    board_t *board = &boards[selected];
    *lost = 0;
    *error = board->error;
    if (!(board->pending & (1U << port))) { return false; }
    board->pending &= ~(1U << port);
    *frame = board->input[port];
    return true;
}
uint8_t addon_io_gateway_send(uint8_t port, const hexcan_gw_frame_t *frame)
{
    board_t *board = &boards[selected];
    assert(port == 1 && board->modes == 2 && frame->id == 0x200U + frame->port);
    if (frame->port == selected * PORTS) {
        ++board->local;
    } else {
        assert(frame->port == (1U - selected) * PORTS + 2);
        unsigned sequence = frame->data[0] + 256U * frame->data[1];
        assert(sequence > board->last_sequence);
        board->last_sequence = sequence;
        unsigned delay = now - (uint32_t)(frame->time_us / 1000U);
        if (delay > board->max_delay) { board->max_delay = delay; }
        ++board->remote;
    }
    return HEXCAN_GW_QUEUED;
}

static hexcan_gw_result_t command(unsigned slot, hexcan_gw_request_t request)
{
    selected = slot;
    request.slot = slot;
    hexcan_gw_result_t result = {.status = HEXCAN_GW_REFUSED};
    if (slot) { peer_gateway_command(NULL, &request, &result); }
    else { addon_gateway_command(NULL, &request, &result); }
    return result;
}

static void start(void)
{
    memset(boards, 0, sizeof(boards));
    hexcan_gw_request_t apply = {.op = HEXCAN_GW_APPLY, .generation = ++generation};
    hexcan_gw_defaults(&apply.config);
    for (unsigned slot = 0; slot < 2; ++slot) {
        unsigned base = slot * PORTS;
        apply.config.port[base + 1].mode = HEXCAN_GW_RW;
        apply.config.routes[base] = 1U << (base + 1);
        apply.config.routes[base + 2] = 1U << ((1U - slot) * PORTS + 1);
    }
    for (unsigned slot = 0; slot < 2; ++slot) {
        assert(command(slot, apply).status == HEXCAN_GW_OK);
    }
}

static void service(unsigned slot, uint8_t pending, unsigned sequence)
{
    selected = slot;
    board_t *board = &boards[slot];
    board->pending = pending;
    for (unsigned p = 0; p < PORTS; ++p) {
        board->input[p] = (hexcan_gw_frame_t){.id = 0x200U + slot * PORTS + p, .len = 8,
            .time_us = (uint64_t)now * 1000U, .data = {(uint8_t)sequence, (uint8_t)(sequence >> 8)}};
    }
    assert(slot ? peer_gateway_service(now) : addon_gateway_service(now));
}

static hexcan_gw_result_t poll_slot(unsigned slot)
{
    return command(slot, (hexcan_gw_request_t){.op = HEXCAN_GW_POLL, .generation = generation});
}

static void drain(unsigned slot)
{
    for (;;) {
        hexcan_gw_result_t result = poll_slot(slot);
        assert(result.status == HEXCAN_GW_OK && result.generation == generation);
        if (!result.count) { return; }
        for (unsigned i = 0; i < result.count; ++i) {
            hexcan_gw_frame_t frame = result.frames[i];
            assert(frame.port / PORTS == slot);
            ++boards[slot].observed;
            if (frame.port % PORTS != 2) { continue; }
            unsigned peer = 1U - slot;
            hexcan_gw_request_t tx = {.op = HEXCAN_GW_TX, .generation = generation,
                .dest = peer * PORTS + 1, .frame = frame};
            assert(command(peer, tx).status == HEXCAN_GW_QUEUED);
        }
    }
}

static void load(unsigned percent, unsigned interval)
{
    start();
    hexcan_gw_result_t initial[2] = {poll_slot(0), poll_slot(1)};
    unsigned expected = 0, burst = 0;
    /* 125 nominal bits per frame. HS2 budget includes its RX, local HS1 and peer FT (1:2:1). */
    for (unsigned ms = 1; ms <= DURATION_MS; ++ms) {
        ++now;
        unsigned hs = ms * 2 * percent / 100 - (ms - 1) * 2 * percent / 100;
        unsigned ft = ms * percent / 100 - (ms - 1) * percent / 100;
        burst += ft;
        for (unsigned n = 0; n < hs; ++n) {
            uint8_t pending = (ft && n == 0) ? 7 : 1;
            service(0, pending, ms);
            service(1, pending, ms);
        }
        if (ms % interval == 0 || ms == DURATION_MS) {
            expected += burst > 12 ? 12 : burst;
            burst = 0;
            drain(0);
            drain(1);
        }
    }
    for (unsigned slot = 0; slot < 2; ++slot) {
        hexcan_gw_result_t end = poll_slot(slot);
        unsigned lost = 0;
        for (unsigned p = 0; p < PORTS; ++p) {
            unsigned count = p == 0 ? 20 * percent : 10 * percent;
            assert(end.port[p].rx_count - initial[slot].port[p].rx_count == count);
            lost += end.port[p].rx_lost - initial[slot].port[p].rx_lost;
        }
        board_t *board = &boards[slot];
        assert(board->local == 20 * percent && board->remote == expected && board->max_delay < interval);
        assert(board->observed + lost == 40 * percent);
        assert(end.port[2].rx_lost - initial[slot].port[2].rx_lost == 10 * percent - expected);
        printf("%u%% %ums %c rx=%u export=%u lost=%u local=%u cross=%u cross_lost=%u max_ms=%u\n",
               percent, interval, 'A' + slot, 40 * percent, board->observed, lost, board->local,
               board->remote, 10 * percent - expected, board->max_delay);
        assert(command(slot, (hexcan_gw_request_t){.op = HEXCAN_GW_STOP}).status == HEXCAN_GW_OK);
    }
}

static void partial_eviction(void)
{
    start();
    for (unsigned i = 1; i <= 12; ++i) { service(0, 2, i); }
    service(0, 4, 13);
    hexcan_slot_health_t health;
    addon_gateway_health(&health);
    assert(health.port[1].rx_peak == 12 && health.port[1].rx_depth == 11 &&
           health.port[1].evicted == 1 && health.port[2].rx_depth == 1);
    for (unsigned batch = 0; batch < 4; ++batch) {
        hexcan_gw_result_t result = poll_slot(0);
        assert(result.count == 3 && result.port[1].rx_lost == 1);
        for (unsigned i = 0; i < result.count; ++i) {
            unsigned index = 3 * batch + i;
            assert(result.frames[i].port == (index ? 1 : 2));
            assert(result.frames[i].data[0] == (index ? index + 1 : 13));
        }
    }
    assert(!poll_slot(0).count);
}

static void faults(void)
{
    now = UINT32_MAX - 50U;
    start();
    boards[0].error = true;
    service(0, 7, 1);
    hexcan_gw_result_t result = poll_slot(0);
    assert(!result.count && !boards[0].local);
    for (unsigned p = 0; p < PORTS; ++p) { assert(result.port[p].rx_lost == 1); }
    boards[0].error = false;
    service(0, 7, 2);
    now += 99;
    service(0, 7, 3);
    ++now;
    result = poll_slot(0);
    assert(result.count == 3 && result.frames[0].port == 2);
    for (unsigned p = 0; p < PORTS; ++p) {
        assert(result.port[p].rx_lost == 2 && result.frames[p].data[0] == 3);
    }
    service(0, 7, 4);
    boards[0].modes = 0; /* Physical TX interlock lost, including pending routed traffic. */
    service(0, 0, 0);
    assert(poll_slot(0).status == HEXCAN_GW_REFUSED && !boards[0].modes);
    now += 200; /* No SPI lease renewal on B for 300 ms. */
    service(1, 0, 0);
    assert(!boards[1].modes && poll_slot(1).status == HEXCAN_GW_REFUSED);
    start();
    for (unsigned slot = 0; slot < 2; ++slot) {
        assert(!poll_slot(slot).count);
        service(slot, 7, 5);
        drain(slot);
    }
    assert(boards[0].remote == 1 && boards[1].remote == 1);
    hexcan_slot_health_t health;
    addon_gateway_health(&health);
    assert(health.first_fault == 4 && health.max_gap_ms == 99 && health.port[2].expired == 1);
    service(0, 7, 6);
    boards[0].modes = 0;
    addon_gateway_power_lost();
    assert(!addon_gateway_active() && poll_slot(0).status == HEXCAN_GW_REFUSED);
    hexcan_gw_request_t restore = {.op = HEXCAN_GW_APPLY, .generation = generation};
    hexcan_gw_defaults(&restore.config);
    assert(command(0, restore).status == HEXCAN_GW_REFUSED);
    restore.generation = ++generation;
    assert(command(0, restore).status == HEXCAN_GW_OK && !boards[0].modes);
    result = poll_slot(0);
    assert(result.status == HEXCAN_GW_OK && !result.count);
    service(0, 7, 7);
    result = poll_slot(0);
    assert(result.count == 3 && !boards[0].modes);
    for (unsigned i = 0; i < result.count; ++i) { assert(result.frames[i].data[0] == 7); }
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "eviction")) { partial_eviction(); return 0; }
    if (argc == 2 && !strcmp(argv[1], "faults")) { faults(); return 0; }
    assert(argc == 1);
    const unsigned rates[] = {25, 50, 90};
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
        load(rates[i], 2);
        load(rates[i], 16);
    }
    return 0;
}
