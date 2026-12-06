#include "tpms_fixture.h"
#include <string.h>

#define TPMS11_ID 0x593U
#define TPMS11_DLC 6U

void tpms_fixture_record(uint32_t step, canview_wire_can_record_t *record)
{
    *record = (canview_wire_can_record_t){
        .bus_id = 0, .can_id = TPMS11_ID, .dlc = TPMS11_DLC,
        .data = {0, 0, 35, 36, 33, 34}
    };
    switch ((step / 3U) % 3U) {
    case 1:
        record->data[0] = 0x40;
        record->data[4] = 28;
        break;
    case 2:
        record->data[5] = UINT8_MAX;
        break;
    default:
        break;
    }
}

bool tpms_fixture_decode(const canview_wire_can_record_t *r, tpms_bench_sample_t *out)
{
    if (!r || !out || r->bus_id != 0 || r->flags != 0 || r->can_id != TPMS11_ID ||
        r->dlc != TPMS11_DLC || r->data[1] != 0 || (r->data[0] & 0x0fU)) {
        return false;
    }
    tpms_bench_sample_t sample = {.warnings = r->data[0] >> 4};
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t raw = r->data[2 + i];
        if (raw == UINT8_MAX) {
            sample.missing |= 1U << i;
        } else if (raw > 99) {
            return false;
        } else {
            sample.pressure[i] = raw * 10U;
        }
    }
    *out = sample;
    return true;
}
