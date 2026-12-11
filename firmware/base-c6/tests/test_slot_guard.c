#include "slot_guard.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

int main(void)
{
    slot_guard_decision_t d = slot_guard_decide(0, 8, SLOT_RESET_SOFTWARE, false);
    assert(d.policy == SLOT_BOOT_RUN && d.next == 0); /* First legacy upgrade, no NVS write. */
    d = slot_guard_decide(0, 8, SLOT_RESET_FAULT, false);
    assert(d.policy == SLOT_BOOT_RUN && d.next == 8);
    d = slot_guard_decide(d.next, 8, SLOT_RESET_OTHER_CLEAN, false);
    assert(d.policy == SLOT_BOOT_RUN && d.next == 8); /* USB/JTAG does not erase history. */
    d = slot_guard_decide(d.next, 7, SLOT_RESET_FAULT, false);
    uint32_t held = SLOT_GUARD_HELD | 8U;
    assert(d.policy == SLOT_BOOT_HOLD && d.next == held);
    d = slot_guard_decide(held, 8, SLOT_RESET_FAULT, false);
    assert(d.policy == SLOT_BOOT_HOLD && d.next == held); /* No repeat write. */
    assert(slot_guard_decide(held, 8, SLOT_RESET_SOFTWARE, true).policy == SLOT_BOOT_HOLD);
    assert(slot_guard_decide(held, 9, SLOT_RESET_SOFTWARE, false).policy == SLOT_BOOT_HOLD);
    assert(slot_guard_decide(held, 9, SLOT_RESET_OTHER_CLEAN, true).policy == SLOT_BOOT_HOLD);
    d = slot_guard_decide(held, 9, SLOT_RESET_SOFTWARE, true);
    assert(d.policy == SLOT_BOOT_TRIAL && d.next == held); /* Failed trial preserves quarantine. */
    d = slot_guard_decide(held, 8, SLOT_RESET_COLD, false);
    assert(d.policy == SLOT_BOOT_RUN && !d.next);
    assert(slot_guard_decide(0, 8, SLOT_RESET_UNKNOWN, false).policy == SLOT_BOOT_HOLD);
    return 0;
}
