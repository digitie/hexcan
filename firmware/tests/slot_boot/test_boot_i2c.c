/* Electrical-level script for the seven TCA9538 transactions used at boot. */
#include "boot_i2c.h"

#undef NDEBUG
#include <assert.h>
#include <stddef.h>

enum event_kind { START, CLOCK, STOP };
typedef struct {
    enum event_kind kind;
    bool host_releases_sda;
    bool target_pulls_low;
    bool target_ack;
} event_t;

static event_t trace[300];
static size_t length, next, nack_at, clock_fault_at, sda_fault_on_fall;
static bool host_sda, host_scl, target_low, sda_fault, scl_fault;
static uint32_t time_us, edge_us;

static void add(enum event_kind kind, bool host_releases, bool target_low_bit, bool ack)
{
    assert(length < sizeof(trace) / sizeof(trace[0]));
    trace[length++] = (event_t){kind, host_releases, target_low_bit, ack};
}

static void expect_send(uint8_t byte)
{
    for (uint8_t mask = 0x80; mask; mask >>= 1) {
        add(CLOCK, (byte & mask) != 0, false, false);
    }
    add(CLOCK, true, true, true);
}

static void expect_register(bool read, uint8_t reg, uint8_t value)
{
    add(START, false, false, false);
    expect_send(0xe0);
    expect_send(reg);
    if (read) {
        add(CLOCK, true, false, false); /* Repeated START setup */
        add(START, false, false, false);
        expect_send(0xe1);
        for (uint8_t mask = 0x80; mask; mask >>= 1) {
            add(CLOCK, true, (value & mask) == 0, false);
        }
        add(CLOCK, true, false, false); /* Master ends the read with NACK. */
    } else {
        expect_send(value);
    }
    add(CLOCK, false, false, false); /* STOP setup */
    add(STOP, true, false, false);
}

bool boot_i2c_read_sda(void) { return host_sda && !target_low && !sda_fault; }
bool boot_i2c_read_scl(void) { return host_scl && !scl_fault; }
void boot_i2c_delay_us(uint32_t us) { time_us += us; }

bool boot_i2c_sda(bool high)
{
    bool before = boot_i2c_read_sda();
    host_sda = high;
    bool after = boot_i2c_read_sda();
    if (before != after && boot_i2c_read_scl()) {
        assert(next < length && trace[next].kind == (after ? STOP : START));
        ++next;
    }
    return true;
}

bool boot_i2c_scl(bool high)
{
    if (high != host_scl) {
        if (high) {
            assert(next < length && trace[next].kind == CLOCK);
            assert(trace[next].host_releases_sda == host_sda);
            scl_fault = next == clock_fault_at;
            target_low = !scl_fault && trace[next].target_pulls_low && next != nack_at;
            ++next;
        } else {
            target_low = false;
            if (next == sda_fault_on_fall) {
                sda_fault = true;
            }
        }
        assert(time_us - edge_us >= 5);
        edge_us = time_us;
    }
    host_scl = high;
    return true;
}

static void idle_bus(void)
{
    next = 0;
    nack_at = SIZE_MAX;
    clock_fault_at = SIZE_MAX;
    sda_fault_on_fall = SIZE_MAX;
    host_scl = true;
    host_sda = true;
    target_low = false;
    sda_fault = false;
    scl_fault = false;
    time_us = edge_us = 0;
}

int main(void)
{
    expect_register(false, 1, 0x0c);
    expect_register(true,  1, 0x0c);
    expect_register(false, 2, 0x00);
    expect_register(true,  2, 0x00);
    expect_register(false, 3, 0x00);
    expect_register(true,  3, 0x00);
    expect_register(true,  0, 0x0c);

    idle_bus();
    assert(boot_i2c_hold_slots() && next == length && host_sda && host_scl);
    for (size_t i = 0; i < length; ++i) {
        if (trace[i].target_ack) {
            idle_bus();
            nack_at = i;
            assert(!boot_i2c_hold_slots());
            assert(next == i + 1 && host_sda && host_scl);
        }
        if (trace[i].kind == CLOCK) {
            idle_bus();
            clock_fault_at = i;
            assert(!boot_i2c_hold_slots());
            assert(next == i + 1 && host_sda && host_scl);
            assert(time_us - edge_us == 1000);
        }
        if (i > 0 && trace[i].kind == START && trace[i - 1].kind == CLOCK) {
            /* SDA jammed after the register-pointer ACK. No rising edge
             * for a repeated START or recovery is allowed. */
            idle_bus();
            sda_fault_on_fall = i - 1;
            assert(!boot_i2c_hold_slots());
            assert(next == i - 1 && host_sda && !host_scl);
        }
    }
    idle_bus();
    sda_fault = true;
    assert(!boot_i2c_hold_slots() && next == 0);
    idle_bus();
    scl_fault = true;
    assert(!boot_i2c_hold_slots() && next == 0);

    length = 0;
    expect_register(true, 3, 0x00);
    expect_register(true, 1, 0x0e);
    expect_register(true, 0, 0x0e);
    expect_register(false, 1, 0x0a);
    expect_register(true, 1, 0x0a);
    expect_register(true, 0, 0x0a);
    idle_bus();
    assert(boot_i2c_select_rom('A', true) && next == length);

    idle_bus();
    scl_fault = true;
    assert(!boot_i2c_reset_slot('A', false) && next == 0 && host_scl);
    return 0;
}
