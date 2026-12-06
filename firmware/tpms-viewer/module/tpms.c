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
    return (snapshot->warning_mask & bit) != 0U ? TPMS_WARNING : TPMS_READING;
}
