#pragma once
#include "canview_wire.h"
#include <stdbool.h>

/* Positive passive Santa Fe DM 2014 candidate. Never initiates diagnostics.
 * First record is FF, next two are CF1, CF2; all from the donor port. */
bool donor_sample_decode(const canview_wire_can_batch_t *batch, uint16_t pressure[4],
                         int8_t temperature[4], uint8_t *missing);
