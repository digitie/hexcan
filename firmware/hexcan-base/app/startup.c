#include "base_startup.h"

void app_main(void)
{
    if (!base_startup_hold_slots()) {
        return;
    }
    /* Bring-up image: keep both STM32s in reset for measurement. */
}
