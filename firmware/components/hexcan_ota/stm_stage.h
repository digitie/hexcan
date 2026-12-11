#pragma once
#include "hexcan_ota.h"

/* Caller owns the common OTA lock for the entire transaction. The first
 * eight bytes of the deployment selector have already been consumed. */
bool hexcan_stm_receive_stage(uint32_t length, hexcan_stm_reader_t read, void *ctx);
bool hexcan_stm_resume_stage(char slot, const uint8_t uid[12], bool restore);
