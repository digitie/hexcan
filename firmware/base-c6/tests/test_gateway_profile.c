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
    assert(gateway_profile_port(&original, "B.FT") == 5 && original.donor == 0);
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
    uint8_t bytes[GATEWAY_PROFILE_BYTES], repacked[GATEWAY_PROFILE_BYTES];
    assert(gateway_profile_pack(&original, bytes));
    assert(gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    assert(gateway_profile_port(&reopened, "monitor") == 4 && reopened.donor == 5);
    assert(gateway_profile_pack(&reopened, repacked) && !memcmp(bytes, repacked, sizeof(bytes)));

    memcpy(bytes, repacked, sizeof(bytes));
    bytes[1] = 1;
    assert(gateway_profile_unpack(&reopened, bytes, GATEWAY_PROFILE_V1_BYTES));
    assert(reopened.donor == 0 && reopened.config.routes[0] == original.config.routes[0]);
    assert(gateway_profile_port(&reopened, "monitor") == 4);
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    assert(!gateway_profile_unpack(&reopened, bytes, 0));
    memcpy(bytes, repacked, sizeof(bytes));
    assert(gateway_profile_unpack(&reopened, bytes, sizeof(bytes)));
    bytes[sizeof(bytes) - 1] = GATEWAY_PORTS + 1;
    assert(!gateway_profile_unpack(&reopened, bytes, sizeof(bytes)) && reopened.donor == 5);
    bytes[sizeof(bytes) - 1] = reopened.donor;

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
