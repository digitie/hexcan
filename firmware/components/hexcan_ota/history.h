#pragma once
#include <stdint.h>
enum { HX_BOOT=1, HX_UPDATE_BEGIN, HX_UPDATE_END, HX_ROLLBACK, HX_CONFIRMED, HX_FAULT, HX_SLOT, HX_POWER };
void hexcan_history_boot(uint32_t release);
void hexcan_history_event(uint32_t kind, uint32_t value);
void hexcan_history_print(void);
