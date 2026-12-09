#include "hexcan_ota.h"
#include "pair_radio.h"
#include "tpms_bench.h"

/* Maintenance target for the Base module. External reset pulldowns keep both
 * Add-ons held while the CAN gateway application is not installed. */
void app_main(void)
{
    if (!hexcan_ota_boot()) {
        bool ready = hexcan_ota_receiver_start();
        if (ready && pair_radio_local_role() == PAIR_ROLE_CONTROLLER) {
            /* Establish the Display session. Only real donor records supplied
             * by an ingress adapter can populate the default telemetry queue. */
            ready = tpms_bench_start(true) == ESP_OK;
        }
        hexcan_ota_health(ready);
    }
}
