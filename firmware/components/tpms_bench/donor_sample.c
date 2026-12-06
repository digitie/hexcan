#include "donor_sample.h"
#include <string.h>

bool donor_sample_decode(const canview_wire_can_batch_t *batch, uint16_t pressure[4],
                         int8_t temperature[4], uint8_t *missing)
{
    if (!batch || !pressure || !temperature || !missing || batch->count != 3) {
        return false;
    }
    for (size_t i=0; i<3; ++i) {
        const canview_wire_can_record_t *r = &batch->records[i];
        if (r->can_id != 0x7de || r->flags || r->dlc != 8 || r->bus_id != 1 ||
            (i && (r->data[0] != 0x20 + i || r->delta_us < batch->records[i-1].delta_us))) {
            return false;
        }
    }
    const uint8_t *first = batch->records[0].data;
    if (memcmp(first, (const uint8_t[]){0x10,0x12,0x61,0x06}, 4)) {
        return false;
    }
    uint8_t data[16];
    memcpy(data, first+4, 4);
    memcpy(data+4, batch->records[1].data+1, 7);
    memcpy(data+11, batch->records[2].data+1, 5);
    *missing = 0;
    for (unsigned i=0; i<4; ++i) {
        uint8_t p = data[i*4], t = data[i*4+1];
        /* No validated per-wheel status bits for this donor. Keep suspect
         * endpoints out of the candidate display, leave missing channels empty. */
        pressure[i] = (p == 0 || p == 255) ? 0 : 2U*p;
        if (!pressure[i]) {
            *missing |= 1U << i;
        }
        temperature[i] = (t == 0 || t > 175) ? INT8_MIN : (int)t - 50;
    }
    return true;
}
