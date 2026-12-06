#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { TPMS_FL, TPMS_FR, TPMS_RL, TPMS_RR, TPMS_WHEEL_COUNT } tpms_wheel_t;
typedef enum {
    TPMS_UNAVAILABLE, TPMS_CANDIDATE, TPMS_ESTIMATED, TPMS_VERIFIED, TPMS_STALE
} tpms_quality_t;

typedef struct {
    uint16_t tenth_psi[TPMS_WHEEL_COUNT];
    tpms_quality_t quality;
    uint8_t unavailable_mask;
    uint8_t warning_mask;
    uint8_t placard_low_mask;
    bool donor_raw, donor_diag, has_temperature;
    uint8_t raw[6];
    int8_t temperature[4]; /* INT8_MIN is missing; degrees Celsius */
} tpms_snapshot_t;

typedef enum { TPMS_NO_READING, TPMS_READING, TPMS_WARNING } tpms_reading_t;

/** Return the display state for one wheel. Unknown, missing or out-of-range data has no reading. */
tpms_reading_t tpms_reading(const tpms_snapshot_t *snapshot, tpms_wheel_t wheel);

/** Axle placard pressures in 0.1 psi. Zero disables that axle. */
uint8_t tpms_placard_low_mask(const tpms_snapshot_t *snapshot, uint8_t previous,
                              uint16_t front, uint16_t rear);
