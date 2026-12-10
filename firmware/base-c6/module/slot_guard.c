#include "slot_guard.h"

slot_guard_decision_t slot_guard_decide(uint32_t saved, uint32_t release, slot_reset_class_t reason,
                                       bool trusted_trial)
{
    slot_guard_decision_t d = {.policy = SLOT_BOOT_RUN, .next = saved};
    if (reason == SLOT_RESET_COLD) {
        d.next = 0;
    } else if (saved & SLOT_GUARD_HELD) {
        bool repair = reason == SLOT_RESET_SOFTWARE && trusted_trial && release > (saved & ~SLOT_GUARD_HELD);
        d.policy = repair ? SLOT_BOOT_TRIAL : SLOT_BOOT_HOLD;
    } else if (reason == SLOT_RESET_FAULT || reason == SLOT_RESET_UNKNOWN) {
        d.next = release > saved ? release : saved;
        if (saved || reason == SLOT_RESET_UNKNOWN) {
            d.next |= SLOT_GUARD_HELD;
            d.policy = SLOT_BOOT_HOLD;
        }
    }
    return d;
}
