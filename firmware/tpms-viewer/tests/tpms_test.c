#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stddef.h>
#include "tpms.h"

static void test_placard(void)
{
    tpms_snapshot_t s = {.quality = TPMS_VERIFIED, .tenth_psi = {288, 289, 280, 281}};
    uint8_t low = tpms_placard_low_mask(&s, 0, 360, 350);
    assert(low == 5U);
    s.tenth_psi[TPMS_FL] = 322;
    s.tenth_psi[TPMS_RL] = 315;
    low = tpms_placard_low_mask(&s, low, 360, 350);
    assert(low == 1U);
    s.placard_low_mask = low;
    s.warning_mask = 8U;
    assert(tpms_reading(&s, TPMS_FL) == TPMS_WARNING);
    assert(tpms_reading(&s, TPMS_RR) == TPMS_WARNING);
    s.tenth_psi[TPMS_FL] = 323;
    assert(tpms_placard_low_mask(&s, low, 360, 350) == 0U);
    s.tenth_psi[TPMS_FL] = 0;
    s.tenth_psi[TPMS_FR] = 1000;
    assert(tpms_placard_low_mask(&s, 15, 360, 0) == 1U);
    s.unavailable_mask = 1U;
    assert(tpms_placard_low_mask(&s, 15, 360, 0) == 0U);
    s.unavailable_mask = 0U;
    s.donor_raw = true;
    assert(tpms_placard_low_mask(&s, 15, 360, 350) == 0U);
    s.donor_raw = false;
    s.donor_diag = true;
    assert(tpms_placard_low_mask(&s, 15, 360, 350) == 0U);
    s.donor_diag = false;
    for (tpms_quality_t q = TPMS_UNAVAILABLE; q <= TPMS_STALE; ++q) {
        if (q != TPMS_VERIFIED) {
            s.quality = q;
            assert(tpms_placard_low_mask(&s, 15, 360, 350) == 0U);
        }
    }
}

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
    test_placard();
    return 0;
}
