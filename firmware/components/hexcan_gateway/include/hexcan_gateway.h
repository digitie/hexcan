#pragma once
#include "canview_wire.h"

#define HEXCAN_GW_PORTS 6U
#define HEXCAN_GW_BATCH 3U
#define HEXCAN_GW_SLOT_PORTS 3U
#define HEXCAN_GW_FILTER_RULES 4U
#define HEXCAN_GW_FILTER_BYTES (2U + 11U * HEXCAN_GW_FILTER_RULES)
#define HEXCAN_GW_REQUEST_BYTES (8U + 11U * HEXCAN_GW_PORTS + HEXCAN_GW_SLOT_PORTS * HEXCAN_GW_FILTER_BYTES)
#define HEXCAN_GW_PACKET 512U
#define HEXCAN_GW_REQUEST 0xf6U
#define HEXCAN_GW_RESULT 0xf7U

enum { HEXCAN_GW_RO, HEXCAN_GW_RW };
enum { HEXCAN_GW_FORMAT_CLASSIC, HEXCAN_GW_FORMAT_FD, HEXCAN_GW_FORMAT_BRS, HEXCAN_GW_FORMAT_AUTO };
enum { HEXCAN_GW_IDE=1, HEXCAN_GW_RTR=2, HEXCAN_GW_FD=4, HEXCAN_GW_BRS=8, HEXCAN_GW_ESI=16 };
enum { HEXCAN_GW_RAW, HEXCAN_GW_ECHO };
enum { HEXCAN_GW_OFFLINE, HEXCAN_GW_SCANNING, HEXCAN_GW_LOCKED, HEXCAN_GW_FAULT, HEXCAN_GW_AMBIGUOUS };
enum { HEXCAN_GW_SEEN_CLASSIC=1, HEXCAN_GW_SEEN_FD=2, HEXCAN_GW_SEEN_BRS=4 };
enum { HEXCAN_GW_POLL=1, HEXCAN_GW_APPLY, HEXCAN_GW_TX, HEXCAN_GW_STOP, HEXCAN_GW_SEND };
enum { HEXCAN_GW_OK, HEXCAN_GW_REFUSED, HEXCAN_GW_QUEUED, HEXCAN_GW_BUSY, HEXCAN_GW_FAILED };

typedef struct {
    uint32_t nominal_bps, data_bps;  /* 0 permits passive detection; fixed CLASSIC/FD use data_bps=0. */
    uint8_t mode, format;
} hexcan_gw_port_t;

typedef struct {
    hexcan_gw_port_t port[HEXCAN_GW_PORTS]; /* A.HS1, A.HS2, A.FT, B.HS1, B.HS2, B.FT. */
    uint8_t routes[HEXCAN_GW_PORTS];       /* One destination mask per global raw source. */
} hexcan_gw_config_t;

typedef struct {
    uint64_t time_us;         /* Source STM clock. */
    uint32_t id;
    uint8_t port, flags, len, origin;
    uint8_t data[64];         /* len is decoded byte count, or Classic RTR requested byte count. */
} hexcan_gw_frame_t;

enum { HEXCAN_GW_FILTER_ALL, HEXCAN_GW_FILTER_MATCH, HEXCAN_GW_FILTER_OFF };
enum { HEXCAN_GW_ORIGIN_ANY, HEXCAN_GW_ORIGIN_RX, HEXCAN_GW_ORIGIN_ECHO };

typedef struct {
    uint32_t id, mask;
    uint8_t flags, flag_mask, origin;
} hexcan_gw_filter_rule_t;

typedef struct {
    hexcan_gw_filter_rule_t rule[HEXCAN_GW_FILTER_RULES];
    uint8_t mode, count;
} hexcan_gw_filter_t;

typedef struct {
    uint32_t nominal_bps, data_bps, rx_count, tx_count, rx_lost, tx_lost;
    uint8_t mode, format, state, observed;
} hexcan_gw_status_t;

typedef struct {
    uint8_t op, slot, dest;   /* TX keeps frame.port as its original source, dest is the new port. */
    uint32_t generation;
    hexcan_gw_config_t config;
    union {
        hexcan_gw_frame_t frame;
        hexcan_gw_filter_t filter[HEXCAN_GW_SLOT_PORTS]; /* Optional APPLY extension, local port order. */
    };
} hexcan_gw_request_t;

typedef struct {
    uint8_t op, slot, status, count;
    uint32_t generation;      /* Actual active generation, zero when inactive. */
    hexcan_gw_status_t port[3];
    bool filters_active;
    uint32_t filtered[HEXCAN_GW_SLOT_PORTS];
    hexcan_gw_frame_t frames[HEXCAN_GW_BATCH];
} hexcan_gw_result_t;

void hexcan_gw_defaults(hexcan_gw_config_t *config);
bool hexcan_gw_config_valid(const hexcan_gw_config_t *config);
bool hexcan_gw_frame_valid(const hexcan_gw_frame_t *frame);
bool hexcan_gw_frame_fits(const hexcan_gw_port_t *port, const hexcan_gw_frame_t *frame);
uint8_t hexcan_gw_destinations(const hexcan_gw_config_t *active, const hexcan_gw_frame_t *frame);
bool hexcan_gw_filter_valid(const hexcan_gw_filter_t *filter);
/* The datapath passes validated filter settings and a decoded frame. */
bool hexcan_gw_filter_matches(const hexcan_gw_filter_t *filter, const hexcan_gw_frame_t *frame);
bool hexcan_gw_filters_enabled(const hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS]);
bool hexcan_gw_filter_pack(const hexcan_gw_filter_t *filter, uint8_t out[HEXCAN_GW_FILTER_BYTES]);
bool hexcan_gw_filter_unpack(hexcan_gw_filter_t *filter, const uint8_t in[HEXCAN_GW_FILTER_BYTES]);

typedef void (*hexcan_gw_handler_t)(void *ctx, const hexcan_gw_request_t *req, hexcan_gw_result_t *result);
typedef struct {
    uint32_t token, sequence;
    size_t request_len, result_len;
    bool fresh;
    uint8_t request[HEXCAN_GW_REQUEST_BYTES], result[HEXCAN_GW_PACKET];
} hexcan_gw_cache_t;

/** All operations are bound to one live v1 POLL/SNAPSHOT tuple. Both numbers must be nonzero. */
size_t hexcan_gw_encode(uint32_t token, uint32_t sequence, const hexcan_gw_request_t *request,
                        uint8_t out[HEXCAN_GW_PACKET]);
/** The calling STM enforces lease, active profile and hardware policy. Zero-init cache at boot.
 *  Fresh=true only for the first valid dispatch. A malformed handler result also consumes the ticket.
 *  Pass zero token/sequence after loss of lease; a repeated request never renews one. */
size_t hexcan_gw_reply(hexcan_gw_cache_t *cache, uint32_t token, uint32_t sequence,
                       const canview_wire_view_t *request, hexcan_gw_handler_t handle,
                       void *ctx, uint8_t out[HEXCAN_GW_PACKET]);
bool hexcan_gw_accept(const canview_wire_view_t *view, uint32_t token, uint32_t sequence,
                      uint8_t op, hexcan_gw_result_t *result);
