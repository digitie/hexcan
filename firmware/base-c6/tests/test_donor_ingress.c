#include "donor_ingress.h"
#include "canview_espnow.h"
#include "donor_sample.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

/* USB test vectors from espnow-mock/tests/bench.py. Physical channel is B.HS2. */
static const uint8_t port = 4;
static const uint32_t generation = 9;
static const uint8_t diag[3][8] = {
    {0x10, 0x12, 0x61, 0x06, 0xb6, 0x5f, 0, 0},
    {0x21, 0xc6, 0x63, 0, 0, 0xb3, 0x54, 0},
    {0x22, 0, 0xb0, 0x50, 0, 0, 0x35, 0x35}
};

static bool append(donor_ingress_t *state, canview_wire_can_batch_t *out, unsigned index,
                   uint32_t lost, uint64_t stm_us, uint64_t c6_us)
{
    hexcan_gw_frame_t f = {.id=0x7de, .len=8, .port=port, .time_us=stm_us};
    memcpy(f.data, diag[index], 8);
    return donor_ingress_receive(state, generation, lost, &f, c6_us, out);
}

static canview_wire_can_batch_t roundtrip(const canview_wire_can_batch_t *out)
{
    uint8_t payload[CANVIEW_MAX_PAYLOAD_SIZE];
    size_t length = 0;
    canview_wire_can_batch_t received;
    CHECK(canview_wire_can_batch_encode(out, payload, sizeof(payload), &length) == CANVIEW_OK);
    CHECK(canview_wire_can_batch_decode(payload, length, &received) == CANVIEW_OK);
    return received;
}

int main(void)
{
    donor_ingress_t state;
    canview_wire_can_batch_t out;
    hexcan_gw_frame_t raw = {.id=0x593, .len=6, .port=port, .time_us=20,
                             .data={0, 0, 0x23, 0x24, 0x21, 0x22}};
    donor_ingress_select(&state, DONOR_INGRESS_OFF, 0);
    CHECK(!donor_ingress_receive(&state, generation, 0, &raw, 1000, &out));
    donor_ingress_select(&state, port, generation);
    CHECK(!donor_ingress_receive(&state, generation - 1, 0, &raw, 1000, &out));
    hexcan_gw_frame_t wrong = raw;
    wrong.port = 1;
    CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    wrong = raw;
    wrong.origin = HEXCAN_GW_ECHO;
    CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    wrong = raw;
    const uint8_t flags[] = {HEXCAN_GW_IDE, HEXCAN_GW_FD, HEXCAN_GW_RTR};
    for (unsigned i = 0; i < sizeof(flags); ++i) {
        wrong.flags = flags[i];
        CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    }
    wrong = raw;
    wrong.len = 8;
    CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    wrong.id = 0x386;
    CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    wrong.id = 0x387;
    CHECK(!donor_ingress_receive(&state, generation, 0, &wrong, 1000, &out));
    CHECK(donor_ingress_receive(&state, generation, 0, &raw, 1000, &out));
    canview_wire_can_batch_t wire = roundtrip(&out);
    CHECK(wire.count == 1 && wire.base_time_us == 1000 && wire.records[0].delta_us == 0);
    CHECK(wire.records[0].bus_id == 1 && wire.records[0].can_id == raw.id && wire.records[0].dlc == 6);
    CHECK(!memcmp(wire.records[0].data, raw.data, 6));

    CHECK(!append(&state, &out, 0, 0, 200, 1100));
    CHECK(!append(&state, &out, 1, 0, 500, 1200));
    CHECK(append(&state, &out, 2, 0, 65200, 66100));
    wire = roundtrip(&out);
    CHECK(wire.count == 3 && wire.base_time_us == 1100 && wire.records[1].delta_us == 300);
    CHECK(wire.records[2].delta_us == 65000);
    uint16_t pressure[4];
    int8_t temperature[4];
    uint8_t missing;
    CHECK(donor_sample_decode(&wire, pressure, temperature, &missing) && !missing);
    CHECK(pressure[0] == 364 && pressure[3] == 352 && temperature[0] == 45 && temperature[3] == 30);

    CHECK(!append(&state, &out, 0, 0, 70000, 70000));
    CHECK(!append(&state, &out, 2, 0, 71000, 71000));
    CHECK(!append(&state, &out, 1, 0, 72000, 72000));
    CHECK(!append(&state, &out, 2, 0, 73000, 73000));
    CHECK(!append(&state, &out, 0, 0, 74000, 74000));
    CHECK(!append(&state, &out, 1, 0, 75000, 139001));
    CHECK(!append(&state, &out, 2, 0, 76000, 140000));
    CHECK(!append(&state, &out, 0, 0, 100000, 141000));
    CHECK(!append(&state, &out, 1, 0, 165001, 142000));
    CHECK(!append(&state, &out, 2, 0, 166000, 143000));

    /* Loss reported together with a queued first frame must not permit assembly. */
    CHECK(!append(&state, &out, 0, 1, 167000, 144000));
    CHECK(!append(&state, &out, 1, 1, 168000, 145000));
    CHECK(!append(&state, &out, 2, 1, 169000, 146000));
    raw.time_us = 170000;
    CHECK(donor_ingress_receive(&state, generation, 1, &raw, 147000, &out));
    CHECK(!append(&state, &out, 0, 1, 420000, 394000));
    CHECK(!append(&state, &out, 1, 1, 421000, 395000));
    CHECK(append(&state, &out, 2, 1, 422000, 396000));

    CHECK(!append(&state, &out, 0, 1, 423000, 397000));
    CHECK(!append(&state, &out, 1, 1, 422500, 398000));
    CHECK(!append(&state, &out, 2, 1, 424000, 399000));
    CHECK(!append(&state, &out, 0, 1, 425000, 400000));
    donor_ingress_select(&state, 1, generation + 1);
    CHECK(!append(&state, &out, 1, 1, 426000, 401000));
    CHECK(!append(&state, &out, 2, 1, 427000, 402000));
    wrong = raw;
    wrong.port = 1;
    CHECK(donor_ingress_receive(&state, generation + 1, 0, &wrong, 402000, &out));
    return 0;
}
