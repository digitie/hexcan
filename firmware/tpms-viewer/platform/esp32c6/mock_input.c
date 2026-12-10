#include "mock_input.h"
#include "tpms_bench.h"
#include "esp_timer.h"
#include <string.h>

int64_t mock_input_now_ms(void) { return esp_timer_get_time() / 1000; }
mock_input_status_t mock_input_start(void)
{
    esp_err_t status = tpms_bench_start(false);
    if (status == ESP_OK) { return MOCK_INPUT_READY; }
    return status == ESP_ERR_NO_MEM ? MOCK_INPUT_NO_MEMORY : MOCK_INPUT_UNAVAILABLE;
}

bool mock_input_next(mock_input_event_t *event)
{
    tpms_bench_event_t packet;
    if (!event || !tpms_bench_receive(&packet)) return false;
    *event = (mock_input_event_t){
        .seq = packet.sequence, .received_ms = packet.captured_ms,
        .snapshot = {.quality = packet.donor ? TPMS_CANDIDATE : TPMS_VERIFIED,
            .warning_mask=packet.sample.warnings, .unavailable_mask=packet.sample.missing,
            .donor_raw=packet.donor && !packet.diagnostic, .donor_diag=packet.diagnostic,
            .has_temperature=!packet.donor || packet.diagnostic}
    };
    memcpy(event->snapshot.tenth_psi,packet.sample.pressure,sizeof(packet.sample.pressure));
    memcpy(event->snapshot.temperature,packet.temperature,sizeof(packet.temperature));
    memcpy(event->snapshot.raw,packet.raw,sizeof(packet.raw));
    return true;
}
