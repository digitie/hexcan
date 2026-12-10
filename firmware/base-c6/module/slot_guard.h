#ifndef HEXCAN_SLOT_GUARD_H
#define HEXCAN_SLOT_GUARD_H
#include "slot_recovery.h"
#include <stdint.h>

#define SLOT_GUARD_HELD UINT32_C(0x80000000)
typedef enum {
    SLOT_RESET_COLD, SLOT_RESET_FAULT, SLOT_RESET_SOFTWARE, SLOT_RESET_OTHER_CLEAN, SLOT_RESET_UNKNOWN
} slot_reset_class_t;
typedef struct { slot_boot_policy_t policy; uint32_t next; } slot_guard_decision_t;

/** Low 31 bits store the failed release. A missing record is passed as zero.
 * A held record is kept throughout an admitted trial until separate confirmation. */
slot_guard_decision_t slot_guard_decide(uint32_t saved, uint32_t release, slot_reset_class_t reason,
                                       bool trusted_trial);
#endif
