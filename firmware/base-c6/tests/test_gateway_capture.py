"""Exercise the production SPI receive callback at its queue and forwarding boundaries."""
import os
from pathlib import Path
import re
import subprocess
import tempfile


MODEL = r"""
#include "slot_gateway.h"
#include "donor_ingress.h"
#include <assert.h>
#include <stdatomic.h>

static hexcan_gw_config_t active;
static hexcan_gw_filter_t active_filter[HEXCAN_GW_PORTS];
static uint32_t generation = 7;
static bool running = true, queue_full;
static donor_ingress_t donor;
static atomic_uint capture_session = 3, capture_mask, capture_serial, capture_lost;
static unsigned capture_queue, forwarded, enqueue_attempts, enqueued;

#define portENTER_CRITICAL(lock) ((void)0)
#define portEXIT_CRITICAL(lock) ((void)0)
enum { pdPASS = 1 };

typedef struct {
    hexcan_gw_frame_t frame;
    uint64_t received_us;
    uint32_t generation, serial, session;
} capture_item_t;
static capture_item_t captured;

static int xQueueSend(unsigned queue, const capture_item_t *item, unsigned wait)
{
    assert(queue == capture_queue && wait == 0);
    ++enqueue_attempts;
    if (queue_full) { return 0; }
    ++enqueued;
    captured = *item;
    return pdPASS;
}

bool slot_uart_gateway_forward(char source, char destination, uint8_t dest, uint32_t gen,
                               const hexcan_gw_frame_t *frame)
{
    assert((source == 'A' && destination == 'B' && dest == 3 && frame->port == 0) ||
           (source == 'B' && destination == 'A' && dest == 0 && frame->port == 3));
    assert(gen == generation && frame->origin == HEXCAN_GW_RAW);
    ++forwarded;
    return true;
}

static int64_t esp_timer_get_time(void) { return 1000; }

bool slot_uart_gateway_status(char slot, slot_gateway_status_t *status)
{
    (void)slot;
    (void)status;
    assert(false && "ordinary capture traffic reached the donor branch");
    return false;
}

bool tpms_bench_donor_publish(const canview_wire_can_batch_t *batch, uint32_t epoch);
"""

CASES = r"""
int main(void)
{
    hexcan_gw_defaults(&active);
    active.port[0].mode = active.port[1].mode = active.port[3].mode = HEXCAN_GW_RW;
    active.routes[0] = (1U << 1) | (1U << 3);
    active.routes[3] = 1U << 0;
    assert(hexcan_gw_config_valid(&active));
    capture_mask = (1U << 0) | (1U << 3);
    active_filter[0].mode = active_filter[3].mode = HEXCAN_GW_FILTER_OFF;
    hexcan_gw_frame_t frame = {.port = 0, .id = 0x123, .len = 8};
    observe_gateway('A', generation, &frame);
    frame.port = 3;
    observe_gateway('B', generation, &frame);
    assert(forwarded == 2 && enqueue_attempts == 0 && capture_serial == 0);

    frame.port = 0;
    active_filter[0] = (hexcan_gw_filter_t){.mode = HEXCAN_GW_FILTER_MATCH, .count = 1,
        .rule = {{.id = 0x123, .mask = 0x7ff, .flag_mask = HEXCAN_GW_IDE, .origin = HEXCAN_GW_ORIGIN_ANY}}};
    frame.id = 0x124;
    observe_gateway('A', generation, &frame);
    assert(forwarded == 3 && enqueue_attempts == 0 && capture_serial == 0);
    frame.id = 0x123;
    observe_gateway('A', generation, &frame);
    assert(forwarded == 4 && enqueue_attempts == 1 && enqueued == 1);
    assert(capture_serial == 1 && captured.frame.id == 0x123 && captured.serial == 1);
    assert(captured.generation == generation && captured.session == 3 && captured.received_us == 1000);

    frame.origin = HEXCAN_GW_ECHO;
    observe_gateway('A', generation, &frame);
    assert(forwarded == 4 && enqueue_attempts == 2 && enqueued == 2);
    assert(capture_serial == 2 && captured.frame.origin == HEXCAN_GW_ECHO);
    frame.origin = HEXCAN_GW_RAW;
    queue_full = true;
    observe_gateway('A', generation, &frame);
    assert(forwarded == 5 && enqueue_attempts == 3 && enqueued == 2);
    assert(capture_serial == 3 && capture_lost == 1 && captured.serial == 2);

    capture_mask = 1U << 3; /* MON applies independently of the subscription. */
    observe_gateway('A', generation, &frame);
    assert(forwarded == 6 && enqueue_attempts == 3 && capture_serial == 3 && capture_lost == 1);
    capture_mask = 1U << 0;
    observe_gateway('A', generation - 1, &frame);
    observe_gateway('B', generation, &frame);
    frame.len = 9;
    observe_gateway('A', generation, &frame);
    frame.len = 8;
    running = false;
    observe_gateway('A', generation, &frame);
    assert(forwarded == 6 && enqueue_attempts == 3 && capture_serial == 3 && capture_lost == 1);

    /* A and B must use separate filter and monitor bits despite sharing local port 0. */
    ++generation;
    running = true;
    queue_full = false;
    capture_mask = 1U << 3;
    active_filter[0] = (hexcan_gw_filter_t){.mode = HEXCAN_GW_FILTER_OFF};
    active_filter[3].mode = HEXCAN_GW_FILTER_ALL;
    frame.port = 3;
    observe_gateway('B', generation, &frame);
    assert(forwarded == 7 && enqueue_attempts == 4 && enqueued == 3);
    assert(capture_serial == 4 && capture_lost == 1);
    assert(captured.frame.port == 3 && captured.generation == generation && captured.serial == 4);
    return 0;
}

bool tpms_bench_donor_publish(const canview_wire_can_batch_t *batch, uint32_t epoch)
{
    (void)batch;
    (void)epoch;
    assert(false && "ordinary capture traffic attempted to publish TPMS data");
    return false;
}
"""


def main():
    base = Path(__file__).resolve().parents[1]
    firmware = base.parent
    gateway = firmware / "components/hexcan_gateway"
    bench = firmware / "components/tpms_bench"
    common = firmware / "third_party/canview/shared"
    console = (base / "main/gateway_console.c").read_text(encoding="utf-8")
    callback = re.search(r"^static void observe_gateway\([^\n]*\)\n\{.*?^\}", console, re.MULTILINE | re.DOTALL)
    if callback is None:
        raise ValueError("Missing production gateway receive callback")
    include = [base / "interface", base / "module", gateway / "include", bench / "include",
               common / "interface", common / "protocol/include"]
    with tempfile.TemporaryDirectory() as temp:
        source = Path(temp) / "capture.c"
        source.write_text(MODEL + callback.group() + "\n" + CASES, encoding="utf-8")
        exe = Path(temp) / ("capture.exe" if os.name == "nt" else "capture")
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        *["-I" + str(path) for path in include], str(source), str(gateway / "gateway.c"),
                        str(base / "module/donor_ingress.c"), str(bench / "donor_sample.c"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
