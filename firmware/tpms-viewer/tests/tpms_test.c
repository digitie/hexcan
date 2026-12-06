#include <assert.h>
#include <stddef.h>
#include "tpms.h"

int main(void)
{
    tpms_snapshot_t snapshot = {
        .quality = TPMS_VERIFIED,
        .tenth_psi = {0U, 999U, 1000U, 345U},
        .unavailable_mask = 1U << TPMS_RR,
        .warning_mask = (1U << TPMS_FR) | (1U << TPMS_RR),
    };
    assert(tpms_reading(&snapshot, TPMS_FL) == TPMS_READING);
    assert(tpms_reading(&snapshot, TPMS_FR) == TPMS_WARNING);
    assert(tpms_reading(&snapshot, TPMS_RL) == TPMS_NO_READING);
    assert(tpms_reading(&snapshot, TPMS_RR) == TPMS_NO_READING);
    assert(tpms_reading(NULL, TPMS_FL) == TPMS_NO_READING);
    assert(tpms_reading(&snapshot, TPMS_WHEEL_COUNT) == TPMS_NO_READING);

    const tpms_quality_t hidden[] = {
        TPMS_UNAVAILABLE, TPMS_CANDIDATE, TPMS_ESTIMATED, TPMS_STALE
    };
    for (size_t i = 0; i < sizeof(hidden) / sizeof(hidden[0]); ++i) {
        snapshot.quality = hidden[i];
        assert(tpms_reading(&snapshot, TPMS_FR) == TPMS_NO_READING);
    }
    return 0;
}
