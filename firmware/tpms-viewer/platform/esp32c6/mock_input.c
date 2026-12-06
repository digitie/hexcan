#include "mock_input.h"
#include "tpms_bench.h"
#include "esp_timer.h"
#include <string.h>

int64_t mock_input_now_ms(void) { return esp_timer_get_time() / 1000; }
bool mock_input_start(void) { return tpms_bench_start(false) == ESP_OK; }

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
