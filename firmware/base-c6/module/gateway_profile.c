#include "gateway_profile.h"
#include <string.h>

const char *const gateway_port_names[GATEWAY_PORTS] = {
    "A.HS1", "A.HS2", "A.FT", "B.HS1", "B.HS2", "B.FT"
};

void gateway_profile_default(gateway_profile_t *profile)
{
    memset(profile, 0, sizeof(*profile));
    hexcan_gw_defaults(&profile->config);
    for (unsigned port = 0; port < GATEWAY_PORTS; ++port) {
        profile->config.port[port].nominal_bps = 0;
        profile->filter[port].mode = HEXCAN_GW_FILTER_OFF;
        if (port % 3U != 2U) { profile->config.port[port].format = HEXCAN_GW_FORMAT_AUTO; }
    }
}

int gateway_profile_port(const gateway_profile_t *profile, const char *name)
{
    if (!name || !*name) { return -1; }
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        if (!strcmp(gateway_port_names[i], name) || !strcmp(profile->alias[i], name)) { return (int)i; }
    }
    return -1;
}

bool gateway_profile_alias(gateway_profile_t *profile, unsigned port, const char *alias)
{
    if (port >= GATEWAY_PORTS || !alias) { return false; }
    size_t length = strlen(alias);
    if (length >= GATEWAY_ALIAS_BYTES || !strcmp(alias, "ALL") || !strcmp(alias, "OFF") ||
        !strcmp(alias, "-")) { return false; }
    for (size_t i = 0; i < length; ++i) {
        char c = alias[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) { return false; }
    }
    int owner = gateway_profile_port(profile, alias);
    if (owner >= 0 && (unsigned)owner != port) { return false; }
    memset(profile->alias[port], 0, GATEWAY_ALIAS_BYTES);
    memcpy(profile->alias[port], alias, length);
    return true;
}

static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) { p[i] = (uint8_t)(value >> (i * 8U)); }
}

static uint32_t get32(const uint8_t *p)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) { value |= (uint32_t)p[i] << (i * 8U); }
    return value;
}

bool gateway_profile_pack(const gateway_profile_t *p, uint8_t out[GATEWAY_PROFILE_BYTES])
{
    if (!p || !out || p->donor > GATEWAY_PORTS || !hexcan_gw_config_valid(&p->config)) { return false; }
    *out++ = 'G';
    *out++ = 3;
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        const hexcan_gw_port_t *port = &p->config.port[i];
        put32(out, port->nominal_bps);
        put32(out + 4, port->data_bps);
        out[8] = port->mode;
        out[9] = port->format;
        out[10] = p->config.routes[i];
        memcpy(out + 11, p->alias[i], GATEWAY_ALIAS_BYTES);
        out += 11 + GATEWAY_ALIAS_BYTES;
    }
    *out++ = p->donor;
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i, out += HEXCAN_GW_FILTER_BYTES) {
        if (!hexcan_gw_filter_pack(&p->filter[i], out)) { return false; }
    }
    return true;
}

bool gateway_profile_unpack(gateway_profile_t *p, const uint8_t *in, size_t size)
{
    if (!p || !in) { return false; }
    uint8_t version;
    if (size == GATEWAY_PROFILE_BYTES) { version = 3; }
    else if (size == GATEWAY_PROFILE_V2_BYTES) { version = 2; }
    else if (size == GATEWAY_PROFILE_V1_BYTES) { version = 1; }
    else { return false; }
    if (in[0] != 'G' || in[1] != version) { return false; }
    in += 2;
    gateway_profile_t candidate;
    gateway_profile_default(&candidate);
    for (unsigned i = 0; i < GATEWAY_PORTS; ++i) {
        candidate.config.port[i] = (hexcan_gw_port_t){
            .nominal_bps=get32(in), .data_bps=get32(in + 4), .mode=in[8], .format=in[9]
        };
        candidate.config.routes[i] = in[10];
        const char *alias = (const char *)(in + 11);
        if (!memchr(alias, 0, GATEWAY_ALIAS_BYTES) || !gateway_profile_alias(&candidate, i, alias)) { return false; }
        in += 11 + GATEWAY_ALIAS_BYTES;
    }
    if (version >= 2) { candidate.donor = *in++; }
    if (version == 3) {
        for (unsigned i = 0; i < GATEWAY_PORTS; ++i, in += HEXCAN_GW_FILTER_BYTES) {
            if (!hexcan_gw_filter_unpack(&candidate.filter[i], in)) { return false; }
        }
    }
    if (candidate.donor > GATEWAY_PORTS || !hexcan_gw_config_valid(&candidate.config)) { return false; }
    *p = candidate;
    return true;
}

uint32_t gateway_profile_crc(const uint8_t *bytes, size_t size)
{
    uint32_t crc=UINT32_MAX;
    if (!bytes) { return 0; }
    for (size_t i=0;i<size;++i) {
        crc ^= bytes[i];
        for (unsigned b=0;b<8;++b) { crc=(crc>>1)^((crc&1U) ? 0xedb88320U : 0); }
    }
    return ~crc;
}

bool gateway_profile_begin(gateway_import_t *s, size_t size, uint32_t crc)
{
    if (!s) { return false; }
    s->size=s->used=0;
    if (size!=GATEWAY_PROFILE_BYTES && size!=GATEWAY_PROFILE_V1_BYTES &&
        size!=GATEWAY_PROFILE_V2_BYTES) { return false; }
    s->size=size;
    s->checksum=crc;
    return true;
}

bool gateway_profile_write(gateway_import_t *s, size_t offset, const uint8_t *block, size_t size)
{
    if (!s || !block || !size || s->size>sizeof(s->bytes) || s->used!=offset ||
        offset>s->size || size>s->size-offset) { return false; }
    memcpy(s->bytes+offset,block,size);
    s->used+=size;
    return true;
}

bool gateway_profile_finish(gateway_import_t *s, gateway_profile_t *draft)
{
    if (!s) { return false; }
    gateway_profile_t candidate;
    bool valid=draft && s->size && s->size<=sizeof(s->bytes) && s->size==s->used &&
               gateway_profile_crc(s->bytes,s->size)==s->checksum &&
               gateway_profile_unpack(&candidate,s->bytes,s->size);
    if (valid) {
        uint8_t canonical[GATEWAY_PROFILE_BYTES];
        valid=gateway_profile_pack(&candidate,canonical) &&
              !memcmp(canonical+2,s->bytes+2,s->size-2);
        if (valid) { *draft=candidate; }
    }
    s->size=0;
    return valid;
}
