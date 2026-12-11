#ifndef HEXCAN_SLOT_UPDATE_H
#define HEXCAN_SLOT_UPDATE_H
#include "hexcan_ota.h"
#include "hexcan_stm_info.h"

typedef enum {
    SLOT_UPDATE_IDLE, SLOT_UPDATE_PROBE, SLOT_UPDATE_ROM, SLOT_UPDATE_ERASE,
    SLOT_UPDATE_WRITE, SLOT_UPDATE_VERIFY, SLOT_UPDATE_BOOT, SLOT_UPDATE_RUNNING,
    SLOT_UPDATE_FAILED, SLOT_UPDATE_HELD
} slot_update_phase_t;
typedef struct { slot_update_phase_t phase; uint32_t bytes, length; bool active; } slot_update_status_t;
/** Borrow only a configured local slot in RO. No reset or mode change. */
bool slot_update_probe(char slot, hexcan_stm_info_t *out);
/** Registered only on a healthy Controller; callback of the verified, serialized staging layer. */
bool slot_update_install(const hexcan_stm_install_t *image);
bool slot_update_cancel(char slot, const uint8_t uid[12]);
bool slot_update_status(char slot, slot_update_status_t *out);
const char *slot_update_phase_name(slot_update_phase_t phase);
#endif
