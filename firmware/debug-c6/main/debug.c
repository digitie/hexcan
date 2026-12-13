#include "debug_web.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "pair_radio.h"
#include "xiao_radio.h"

void app_main(void)
{
    hexcan_watchdog_start();
    hexcan_watchdog_subscribe();
    bool radio_ready = xiao_radio_prepare();
    if (!hexcan_ota_boot_with_radio(radio_ready)) {
#ifdef CONFIG_HEXCAN_DEBUG_M5STACK_NANOC6
        if (radio_ready) { debug_web_register(); }
#endif
        bool ready = radio_ready && hexcan_ota_debug_start();
        hexcan_ota_health(ready);
        /* A validated Debug binding is installed before its queue and workers are created. */
        if (!ready && (!radio_ready || pair_radio_local_role() == PAIR_ROLE_DEBUG)) {
            hexcan_watchdog_wait_for_reset();
        }
    }
    hexcan_watchdog_unsubscribe();
}
