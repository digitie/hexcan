#include "hexcan_ota.h"
#include "xiao_radio.h"

void app_main(void)
{
    bool radio_ready = xiao_radio_prepare();
    if (!hexcan_ota_boot_with_radio(radio_ready)) {
        hexcan_ota_health(radio_ready && hexcan_ota_debug_start());
    }
}
