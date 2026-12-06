#include "tpms.h"
#include <stddef.h>

#define TPMS_MAX_TENTH_PSI 999U

tpms_reading_t tpms_reading(const tpms_snapshot_t *snapshot, tpms_wheel_t wheel)
{
    if (snapshot == NULL || (unsigned)wheel >= TPMS_WHEEL_COUNT ||
        snapshot->quality != TPMS_VERIFIED) {
        return TPMS_NO_READING;
    }
    const uint8_t bit = (uint8_t)(1U << wheel);
    if ((snapshot->unavailable_mask & bit) != 0U ||
        snapshot->tenth_psi[wheel] > TPMS_MAX_TENTH_PSI) {
        return TPMS_NO_READING;
    }
    return ((snapshot->warning_mask | snapshot->placard_low_mask) & bit) != 0U
               ? TPMS_WARNING : TPMS_READING;
}

uint8_t tpms_placard_low_mask(const tpms_snapshot_t *snapshot, uint8_t previous,
                              uint16_t front, uint16_t rear)
{
    uint8_t result = 0U;
    if (snapshot == NULL || snapshot->donor_raw || snapshot->donor_diag) {
        return result;
    }
    for (tpms_wheel_t wheel = TPMS_FL; wheel < TPMS_WHEEL_COUNT; ++wheel) {
        const uint16_t placard = wheel < TPMS_RL ? front : rear;
        if (placard == 0U || tpms_reading(snapshot, wheel) == TPMS_NO_READING) {
            continue;
        }
        const uint8_t bit = (uint8_t)(1U << wheel);
        const uint32_t pressure = 5U * snapshot->tenth_psi[wheel];
        const uint32_t trip = 4U * placard;
        /* Compare in fifths of 0.1 psi to preserve fractional trip thresholds. */
        if (pressure <= trip || ((previous & bit) != 0U && pressure < trip + 5U * 35U)) {
            result |= bit;
        }
    }
    return result;
}
