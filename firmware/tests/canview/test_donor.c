#include "donor_gateway.h"
#include "donor_sample.h"
#include "tpms_fixture.h"
#include <string.h>
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)

int main(void)
{
    donor_rule_t copy = {.kind=DONOR_COPY_CLASSIC,.vehicle_id=42,.donor_id=43,.dlc=2,
                         .min_interval_ms=10,.max_source_age_ms=50};
    donor_gate_t gate = {.tx_enabled=true,.bus_healthy=true,.vehicle_awake=true};
    donor_schedule_t state={0};
    donor_input_t input={.id=42,.dlc=2,.sampled_ms=UINT32_MAX-5,.data={1,2},.vehicle_rx_standard_data=true};
    donor_output_t out={0};
    CHECK(!donor_gateway_step(NULL,&gate,&input,1,&state,&out));
    CHECK(donor_gateway_step(&copy,&gate,&input,1,&state,&out));
    CHECK(out.id==43 && out.dlc==2 && out.data[1]==2);
    CHECK(!donor_gateway_step(&copy,&gate,&input,20,&state,&out));
    input.sampled_ms=19;
    CHECK(!donor_gateway_step(&copy,&gate,&input,100,&state,&out));
    input.vehicle_rx_standard_data=false;
    CHECK(!donor_gateway_step(&copy,&gate,&input,20,&state,&out));
    copy.kind=DONOR_PERIODIC_CONSTANT; copy.constant[1]=7;
    CHECK(donor_gateway_step(&copy,&gate,NULL,20,&state,&out) && out.data[1]==7);
    gate.vehicle_awake=false;
    CHECK(!donor_gateway_step(&copy,&gate,NULL,30,&state,&out));
    gate.vehicle_awake=true; gate.bus_healthy=false;
    CHECK(!donor_gateway_step(&copy,&gate,NULL,30,&state,&out));
    canview_wire_can_batch_t batch={.count=3};
    const uint8_t raw[3][8]={{0x10,0x12,0x61,6,182,95,0,0},{0x21,198,99,0,0,179,84,0},
                             {0x22,0,176,80,0,0,53,53}};
    for (int i=0;i<3;++i) {
        batch.records[i]=(canview_wire_can_record_t){.bus_id=1,.can_id=0x7de,.dlc=8};
        memcpy(batch.records[i].data,raw[i],8);
    }
    int8_t temperatures[4]; uint16_t pressures[4]; uint8_t missing;
    CHECK(donor_sample_decode(&batch,pressures,temperatures,&missing) && !missing);
    CHECK(pressures[0]==364 && pressures[3]==352 && temperatures[0]==45 && temperatures[3]==30);
    batch.records[0].data[5]=0;
    CHECK(donor_sample_decode(&batch,pressures,temperatures,&missing) && temperatures[0]==INT8_MIN && !missing);
    batch.records[1].flags=1;
    CHECK(!donor_sample_decode(&batch,pressures,temperatures,&missing));
    tpms_bench_sample_t sample;
    tpms_fixture_record(4,&batch.records[0]);
    CHECK(tpms_fixture_decode(&batch.records[0], &sample) && sample.warnings==4 && sample.pressure[2]==280);
    batch.records[0].bus_id=1;
    CHECK(!tpms_fixture_decode(&batch.records[0],&sample));
    return 0;
}
