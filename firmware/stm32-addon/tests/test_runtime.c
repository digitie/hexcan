/* The real STM worker and wire codec run together. Only its board interface is simulated. */
#include "addon_io.h"
#include "runtime.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { WAIT_LEASE = 100 };
typedef struct {
    uint8_t operation, argument, fitted, expected, mask;
    uint32_t id;
} action_t;
static const action_t actions[] = {
    {HEXCAN_SLOT_GET_MODE, 0, 0, HEXCAN_SLOT_OK, 0, 0},
    {HEXCAN_SLOT_SET_MODE, 7, 0, HEXCAN_SLOT_REFUSED, 0, 0},
    {HEXCAN_SLOT_SET_MODE, 5, 5, HEXCAN_SLOT_OK, 5, 0},
    {HEXCAN_SLOT_TX, 0, 5, HEXCAN_SLOT_QUEUED, 5, 0x321},
    {HEXCAN_SLOT_TX, 0, 5, HEXCAN_SLOT_BUSY, 5, 0x321},
    {HEXCAN_SLOT_TX, 2, 5, HEXCAN_SLOT_REFUSED, 5, 0x322},
    {HEXCAN_SLOT_TX, 2, 5, HEXCAN_SLOT_QUEUED, 5, 0x321},
    {HEXCAN_SLOT_TX, 1, 5, HEXCAN_SLOT_REFUSED, 5, 0x321},
    {HEXCAN_SLOT_SET_MODE, 7, 7, HEXCAN_SLOT_OK, 7, 0},
    {HEXCAN_SLOT_TX, 1, 7, HEXCAN_SLOT_QUEUED, 7, 0x321},
    {WAIT_LEASE, 0, 7, 0, 0, 0},
    {HEXCAN_SLOT_GET_MODE, 0, 7, HEXCAN_SLOT_OK, 0, 0},
    {HEXCAN_SLOT_TX, 2, 7, HEXCAN_SLOT_REFUSED, 0, 0x321},
    {HEXCAN_SLOT_SET_MODE, 2, 2, HEXCAN_SLOT_OK, 2, 0},
    {HEXCAN_SLOT_SET_MODE, 0, 2, HEXCAN_SLOT_OK, 0, 0},
};
static uint32_t tick, cycles, token, snapshot, submissions[3];
static size_t step, used, index_in;
static uint8_t input[HEXCAN_SLOT_PACKET], actual;
static canview_uart_stream_t controller;
static bool observed[3], stopped;
static uint32_t lease_wait_start;
static uint32_t completed_iterations;

static void send_poll(void)
{
    used = hexcan_slot_poll(++token, input);
    index_in = 0;
    assert(used);
}
bool addon_io_start(void) { send_poll(); return true; }
void addon_io_watchdog_progress(void) { assert(!stopped); ++completed_iterations; }
void addon_io_idle(void) {}
void addon_io_stop(void) { actual = 0; stopped = true; }
bool addon_io_loopback(void) { return false; }
bool addon_io_seed(uint32_t *seed) { *seed = 12345; return true; }
uint32_t addon_io_now_ms(void) { return tick; }
uint8_t addon_io_modes(void) { return actual; }
bool addon_io_set_modes(uint8_t mask)
{
    actual = (mask & ~actions[step].fitted) ? 0 : mask;
    return actual == mask;
}
bool addon_io_send(const canview_wire_can_record_t *r)
{
    assert(r->bus_id < 3 && (actual & (1U << r->bus_id)));
    assert(r->can_id == 0x321 && r->dlc == 4 && !memcmp(r->data, "TEST", 4));
    submissions[r->bus_id]++;
    return true;
}
bool addon_io_service(void)
{
    tick = ++cycles / 10;
    assert(cycles < 50000);
    return step < sizeof(actions)/sizeof(actions[0]);
}
void addon_io_capture(hexcan_slot_queue_t *q)
{
    if (cycles != 1) { return; }
    for (uint8_t bus = 0; bus < 3; ++bus) {
        hexcan_slot_sample_t sample = {.time_us = 12, .record = {.can_id=10, .bus_id=bus}};
        assert(hexcan_slot_capture(q, &sample));
    }
}
int32_t addon_io_read(void) { return index_in < used ? input[index_in++] : -1; }
bool addon_io_write(uint8_t byte)
{
    canview_wire_view_t view;
    if (canview_uart_stream_feed(&controller, byte, &view) != CANVIEW_OK) { return true; }
    const action_t *a = &actions[step];
    assert(index_in == used);
    if (view.header.message_type == HEXCAN_SLOT_SNAPSHOT) {
        canview_wire_can_batch_t batch;
        bool loopback;
        assert(hexcan_slot_accept(&view, token, &loopback, &batch) && !loopback);
        for (uint8_t i = 0; i < batch.count; ++i) { observed[batch.records[i].bus_id] = true; }
        if (a->operation == WAIT_LEASE) {
            /* Simulate a broken return path: the C6 still sends fresh POLLs but
             * nothing proves a reply made it back. The STM must remove RW. */
            if (!lease_wait_start) { lease_wait_start = tick; }
            if (tick - lease_wait_start >= 330) { assert(!actual); ++step; }
            send_poll();
            return true;
        }
        snapshot = view.header.sequence;
        hexcan_slot_command_t cmd = {.op=a->operation};
        if (cmd.op == HEXCAN_SLOT_SET_MODE) { cmd.rw_mask = a->argument; }
        if (cmd.op == HEXCAN_SLOT_TX) {
            cmd.tx = (canview_wire_can_record_t){.bus_id=a->argument, .can_id=a->id, .dlc=4};
            memcpy(cmd.tx.data, "TEST", 4);
        }
        used = hexcan_slot_command_encode(token, snapshot, &cmd, input);
        index_in = 0;
        assert(used);
    } else {
        hexcan_slot_result_t result;
        assert(hexcan_slot_result_accept(&view, token, snapshot, a->operation, &result));
        assert(result.status == a->expected && result.rw_mask == a->mask);
        if (++step != sizeof(actions)/sizeof(actions[0])) { send_poll(); }
    }
    return true;
}

int main(void)
{
    assert(canview_uart_stream_reset(&controller) == CANVIEW_OK);
    addon_runtime_run();
    assert(stopped && !actual && observed[0] && observed[1] && observed[2]);
    assert(completed_iterations == cycles - 1U);
    assert(submissions[0] == 1 && submissions[1] == 1 && submissions[2] == 1);
    puts("three-channel RX, RO/RW, open gates, policy, TX and half-link expiry passed");
    return 0;
}
