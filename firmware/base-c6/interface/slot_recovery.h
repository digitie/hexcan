#ifndef HEXCAN_SLOT_RECOVERY_H
#define HEXCAN_SLOT_RECOVERY_H

#include <stdbool.h>
typedef enum { SLOT_BOOT_RUN, SLOT_BOOT_HOLD, SLOT_BOOT_TRIAL } slot_boot_policy_t;
/** Called once before OTA startup with both slot resets asserted. */
slot_boot_policy_t slot_recovery_boot(void);
/** True while a repair candidate may exercise only its RO bring-up path. */
bool slot_recovery_trial_readonly(void);
/** Clear a prior hold only once the running candidate is marked VALID. */
bool slot_recovery_confirm(bool repair);

#endif
