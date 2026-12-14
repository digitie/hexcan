#ifdef NDEBUG
#undef NDEBUG
#endif
#include "gateway_profile.h"
#include <assert.h>
#include <string.h>

int main(void)
{
    gateway_profile_t original, reopened;
    gateway_profile_default(&original);
    uint8_t bytes[GATEWAY_PROFILE_BYTES];
    assert(gateway_profile_pack(&original,bytes));
    gateway_import_t session;
    uint32_t crc=gateway_profile_crc(bytes,sizeof(bytes));
    assert(gateway_profile_crc((const uint8_t *)"123456789",9)==0xcbf43926);
    assert(gateway_profile_begin(&session,sizeof(bytes),crc));
    assert(!gateway_profile_write(&session,1,bytes,32));
    assert(gateway_profile_write(&session,0,bytes,32));
    assert(!gateway_profile_finish(&session,&reopened));
    for (unsigned bad=0;bad<2;++bad) {
        assert(gateway_profile_begin(&session,sizeof(bytes),crc^bad));
        assert(gateway_profile_write(&session,0,bytes,sizeof(bytes)));
        assert(gateway_profile_finish(&session,&reopened)==!bad);
    }
    assert(gateway_profile_port(&original, "B.FT") == 5 && original.donor == 0);
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        assert(original.filter[i].mode == HEXCAN_GW_FILTER_OFF && original.filter[i].count == 0);
        assert(original.config.port[i].mode == HEXCAN_GW_RO && original.config.routes[i] == 0);
    }
    assert(gateway_profile_alias(&original, 0, "vehicle"));
    assert(gateway_profile_alias(&original, 4, "monitor"));
    assert(!gateway_profile_alias(&original, 1, "vehicle"));
    assert(!gateway_profile_alias(&original, 1, "ALL"));
    assert(!gateway_profile_alias(&original, 1, "B.HS1"));
    assert(!gateway_profile_alias(&original, 1, "invalid name"));
    original.config.port[0] = (hexcan_gw_port_t){500000, 2000000, HEXCAN_GW_RO, HEXCAN_GW_FORMAT_BRS};
    original.config.port[4] = (hexcan_gw_port_t){250000, 1000000, HEXCAN_GW_RW, HEXCAN_GW_FORMAT_BRS};
    original.config.routes[0] = 1U << 4;
    original.donor = 5;
    original.filter[1] = (hexcan_gw_filter_t){.mode=HEXCAN_GW_FILTER_MATCH, .count=1,
        .rule={{.id=0x593, .mask=0x7ff, .flag_mask=HEXCAN_GW_IDE | HEXCAN_GW_RTR | HEXCAN_GW_FD,
                .origin=HEXCAN_GW_ORIGIN_RX}}};
    original.filter[5].mode = HEXCAN_GW_FILTER_ALL;
    uint8_t repacked[GATEWAY_PROFILE_BYTES];
    assert(gateway_profile_pack(&original, bytes));
    assert(gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    assert(gateway_profile_port(&reopened, "monitor") == 4 && reopened.donor == 5);
    assert(reopened.filter[1].mode == HEXCAN_GW_FILTER_MATCH && reopened.filter[1].rule[0].id == 0x593);
    assert(reopened.filter[5].mode == HEXCAN_GW_FILTER_ALL);
    assert(gateway_profile_pack(&reopened, repacked) && !memcmp(bytes, repacked, sizeof(bytes)));

    memcpy(bytes, repacked, sizeof(bytes));
    bytes[1] = 1;
    assert(gateway_profile_unpack(&reopened, bytes, GATEWAY_PROFILE_V1_BYTES));
    assert(reopened.donor == 0 && reopened.config.routes[0] == original.config.routes[0]);
    assert(gateway_profile_port(&reopened, "monitor") == 4);
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    assert(!gateway_profile_unpack(&reopened, bytes, 0));
    bytes[1] = 2;
    assert(gateway_profile_unpack(&reopened, bytes, GATEWAY_PROFILE_V2_BYTES));
    assert(reopened.donor == 5 && reopened.filter[1].mode == HEXCAN_GW_FILTER_OFF);
    assert(reopened.filter[5].mode == HEXCAN_GW_FILTER_OFF);
    memcpy(bytes, repacked, sizeof(bytes));
    assert(gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    bytes[GATEWAY_PROFILE_V2_BYTES - 1] = GATEWAY_PORTS + 1;
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)) && reopened.donor == 5);
    bytes[GATEWAY_PROFILE_V2_BYTES - 1] = reopened.donor;
    bytes[sizeof(bytes) - 1] = 1;
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    bytes[sizeof(bytes) - 1] = 0;

    bytes[1]++;
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    --bytes[1];
    bytes[12] = 1;
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    bytes[12] = original.config.routes[0];
    memset(bytes + 13, 'A', GATEWAY_ALIAS_BYTES);
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    assert(gateway_profile_pack(&reopened, bytes) && !memcmp(bytes, repacked, sizeof(bytes)));
    assert(gateway_profile_alias(&reopened, 4, ""));
    assert(gateway_profile_port(&reopened, "monitor") < 0);
    return 0;
}
