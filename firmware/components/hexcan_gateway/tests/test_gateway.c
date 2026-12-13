#ifdef NDEBUG
#undef NDEBUG
#endif
#include "hexcan_gateway.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void policy(void)
{
    hexcan_gw_config_t c;
    hexcan_gw_defaults(&c);
    assert(hexcan_gw_config_valid(&c));
    /* All 30 directed pairs and all 15 reciprocal pairs on compatible Classic buses. */
    for (unsigned i = 0; i < 6; ++i) {
        for (unsigned j = 0; j < 6; ++j) {
            hexcan_gw_defaults(&c);
            c.routes[i] = (uint8_t)(1U << j); c.port[j].mode = HEXCAN_GW_RW;
            assert(hexcan_gw_config_valid(&c) == (i != j));
            c.routes[j] = (uint8_t)(1U << i); c.port[i].mode = HEXCAN_GW_RW;
            assert(hexcan_gw_config_valid(&c) == (i != j));
        }
    }
    hexcan_gw_defaults(&c);
    for (unsigned i = 0; i < 6; ++i) { c.port[i].mode = HEXCAN_GW_RW; }
    c.routes[0] = 2|8; c.routes[1] = 1; c.routes[3] = 16;
    assert(hexcan_gw_config_valid(&c)); /* reciprocal with one-way fan-out */
    c.routes[4] = 1; assert(!hexcan_gw_config_valid(&c)); /* non-adjacent loop */
    c.routes[4] = 0; c.routes[3] |= 1; assert(!hexcan_gw_config_valid(&c)); /* two overlapping pairs */
    c.routes[3] = 16; c.port[4].mode = HEXCAN_GW_RO; assert(!hexcan_gw_config_valid(&c));
    c.port[4].mode = HEXCAN_GW_RW; c.port[0].format = HEXCAN_GW_FORMAT_BRS;
    assert(!hexcan_gw_config_valid(&c));
    c.port[1].format = c.port[3].format = c.port[4].format = HEXCAN_GW_FORMAT_BRS;
    c.port[0].data_bps = 4000000; assert(hexcan_gw_config_valid(&c));
    c.port[0].data_bps = 5000000; assert(!hexcan_gw_config_valid(&c));
    c.port[0].data_bps = 0; c.port[0].nominal_bps = 0; assert(hexcan_gw_config_valid(&c));
    c.port[2].format = HEXCAN_GW_FORMAT_AUTO; assert(!hexcan_gw_config_valid(&c));
    c.port[2].format = HEXCAN_GW_FORMAT_CLASSIC; c.routes[0] |= 4;
    assert(!hexcan_gw_config_valid(&c)); /* FD to FT */
    c.routes[0] &= (uint8_t)~4U;
    hexcan_gw_frame_t f = {.flags=HEXCAN_GW_FD|HEXCAN_GW_BRS, .len=64, .id=0x7ff};
    assert(hexcan_gw_destinations(&c,&f) == (2|8));
    f.origin=HEXCAN_GW_ECHO; assert(!hexcan_gw_destinations(&c,&f));
    f.origin=HEXCAN_GW_RAW; f.id=0x800; assert(!hexcan_gw_frame_valid(&f));
    f.flags |= HEXCAN_GW_IDE | HEXCAN_GW_ESI; f.id=0x1fffffff;
    for (unsigned n=0;n<=65;++n) {
        f.len=(uint8_t)n;
        assert(hexcan_gw_frame_valid(&f) == (n<=8 || n==12 || n==16 || n==20 || n==24 || n==32 || n==48 || n==64));
    }
    f.len=8; f.flags |= HEXCAN_GW_RTR; assert(!hexcan_gw_frame_valid(&f));
    f.flags=HEXCAN_GW_IDE|HEXCAN_GW_RTR; assert(hexcan_gw_frame_valid(&f));
    f.flags|=HEXCAN_GW_BRS; assert(!hexcan_gw_frame_valid(&f));
    f.flags=HEXCAN_GW_IDE|HEXCAN_GW_FD; f.port=2; assert(!hexcan_gw_frame_valid(&f));
}

static canview_wire_view_t decode(canview_uart_stream_t *s, const uint8_t *packet, size_t n)
{
    canview_wire_view_t view;
    assert(n && canview_uart_stream_reset(s)==CANVIEW_OK);
    for (size_t i=0;i<n;++i) {
        canview_status_t st=canview_uart_stream_feed(s,packet[i],&view);
        assert(st == (i+1==n ? CANVIEW_OK : CANVIEW_INCOMPLETE));
    }
    return view;
}
typedef struct { unsigned called; hexcan_gw_request_t got; bool bad_result; } mock_t;
static void handler(void *ctx, const hexcan_gw_request_t *req, hexcan_gw_result_t *res)
{
    mock_t *m=ctx;
    ++m->called; m->got=*req;
    res->status = req->op==HEXCAN_GW_TX || req->op==HEXCAN_GW_SEND ? HEXCAN_GW_QUEUED : HEXCAN_GW_OK;
    res->generation=req->generation;
    res->port[0]=(hexcan_gw_status_t){.nominal_bps=500000,.data_bps=4000000,.rx_count=101,.tx_count=23,
        .rx_lost=0xfedcedba,.tx_lost=0x98765432,.mode=1,.format=2,.state=2,.observed=7};
    res->port[1].state=HEXCAN_GW_AMBIGUOUS;
    if (req->op == HEXCAN_GW_APPLY && hexcan_gw_filters_enabled(req->filter)) {
        res->filters_active = true;
        res->filtered[1] = 702;
    }
    res->count=m->bad_result ? 4 : 3;
    for (unsigned i=0;i<3;++i) {
        res->frames[i]=(hexcan_gw_frame_t){.port=(uint8_t)(req->slot*3),.flags=HEXCAN_GW_IDE|HEXCAN_GW_FD|HEXCAN_GW_BRS,
             .id=UINT32_C(0x1fffffff)-i,.len=64,.origin=(uint8_t)(i%2),.time_us=UINT64_C(0x1867abcdef012345)+i};
        for (unsigned j=0;j<64;++j) { res->frames[i].data[j]=(uint8_t)(i+j); }
    }
}

static void wire(void)
{
    uint8_t command[HEXCAN_GW_PACKET], answer[HEXCAN_GW_PACKET], retry[HEXCAN_GW_PACKET];
    hexcan_gw_cache_t cache={0};
    hexcan_gw_request_t req={.op=HEXCAN_GW_APPLY,.generation=4,.slot=1};
    hexcan_gw_defaults(&req.config); req.config.port[0].mode=HEXCAN_GW_RW; req.config.routes[1]=1;
    canview_uart_stream_t rx,tx;
    mock_t m={0};
    size_t sent=hexcan_gw_encode(13,27,&req,command);
    canview_wire_view_t v=decode(&rx,command,sent);
    assert(!hexcan_gw_reply(&cache,12,27,&v,handler,&m,answer));
    assert(!hexcan_gw_reply(&cache,13,28,&v,handler,&m,answer));
    size_t n=hexcan_gw_reply(&cache,13,27,&v,handler,&m,answer);
    assert(n && m.called==1 && cache.fresh && m.got.config.routes[1]==1);
    assert(hexcan_gw_reply(&cache,13,27,&v,handler,&m,retry)==n && !cache.fresh && m.called==1 && !memcmp(retry,answer,n));
    canview_wire_view_t response=decode(&tx,answer,n);
    hexcan_gw_result_t got;
    assert(!hexcan_gw_accept(&response,13,28,HEXCAN_GW_APPLY,&got));
    assert(!hexcan_gw_accept(&response,13,27,HEXCAN_GW_POLL,&got));
    assert(hexcan_gw_accept(&response,13,27,HEXCAN_GW_APPLY,&got) && got.count==3 && got.slot==1);
    assert(got.port[0].rx_lost==0xfedcedba && got.port[0].tx_lost==0x98765432 && got.frames[1].origin==HEXCAN_GW_ECHO);
    assert(got.port[1].state==HEXCAN_GW_AMBIGUOUS);
    assert(got.frames[2].time_us==UINT64_C(0x1867abcdef012347) && got.frames[2].data[63]==65);
    response.payload_size--; assert(!hexcan_gw_accept(&response,13,27,HEXCAN_GW_APPLY,&got));
    assert(!got.count && !got.generation);
    req.op=HEXCAN_GW_STOP; v=decode(&rx,command,hexcan_gw_encode(13,27,&req,command));
    assert(!hexcan_gw_reply(&cache,13,27,&v,handler,&m,retry) && m.called==1);
    req.op=HEXCAN_GW_TX; req.dest=3; req.frame=(hexcan_gw_frame_t){.flags=HEXCAN_GW_FD|HEXCAN_GW_BRS,.len=64,.port=0};
    v=decode(&rx,command,hexcan_gw_encode(14,28,&req,command));
    canview_wire_view_t truncated=v; truncated.payload_size--;
    assert(!hexcan_gw_reply(&cache,14,28,&truncated,handler,&m,answer));
    assert(hexcan_gw_reply(&cache,14,28,&v,handler,&m,cache.result) && m.called==2);
    assert(m.got.frame.port==0 && m.got.dest==3 && m.got.frame.len==64);
    req.dest=5; assert(!hexcan_gw_encode(14,28,&req,command)); /* cannot deliver FD to FT */
    req.dest=3; req.frame.port=3; assert(!hexcan_gw_encode(14,28,&req,command)); /* host only routes cross-slot */
    req.op=HEXCAN_GW_SEND; req.frame.flags=HEXCAN_GW_RTR; req.frame.len=8; memset(req.frame.data,0xab,64);
    v=decode(&rx,command,hexcan_gw_encode(15,29,&req,command));
    assert(v.payload_size==24 && hexcan_gw_reply(&cache,15,29,&v,handler,&m,answer) && m.got.frame.data[0]==0);
    req.op=HEXCAN_GW_POLL; req.dest=0; m.bad_result=true;
    v=decode(&rx,command,hexcan_gw_encode(16,30,&req,command));
    assert(!hexcan_gw_reply(&cache,16,30,&v,handler,&m,answer) && cache.fresh && m.called==4);
    assert(!hexcan_gw_reply(&cache,16,30,&v,handler,&m,answer) && !cache.fresh && m.called==4);
}
static void filter_wire(void)
{
    hexcan_gw_request_t apply = {.op=HEXCAN_GW_APPLY, .generation=42, .slot=1};
    hexcan_gw_defaults(&apply.config);
    apply.filter[0] = (hexcan_gw_filter_t){.mode=HEXCAN_GW_FILTER_MATCH, .count=1,
        .rule={{.id=0x590, .mask=0x7f0, .flag_mask=HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_RTR,
                .origin=HEXCAN_GW_ORIGIN_RX}}};
    apply.filter[1].mode = HEXCAN_GW_FILTER_OFF;
    hexcan_gw_frame_t f = {.id=0x593, .port=3, .len=6};
    assert(hexcan_gw_filter_matches(&apply.filter[0], &f));
    assert(!hexcan_gw_filter_matches(&apply.filter[1], &f));
    assert(hexcan_gw_filter_matches(&apply.filter[2], &f));
    f.flags = HEXCAN_GW_IDE;
    assert(!hexcan_gw_filter_matches(&apply.filter[0], &f));
    f.flags = HEXCAN_GW_RTR;
    assert(!hexcan_gw_filter_matches(&apply.filter[0], &f));
    f.flags = HEXCAN_GW_FD;
    assert(!hexcan_gw_filter_matches(&apply.filter[0], &f));
    f.flags = 0; f.origin = HEXCAN_GW_ECHO;
    assert(!hexcan_gw_filter_matches(&apply.filter[0], &f));
    f.origin = HEXCAN_GW_RAW; f.id = 0x5a0;
    assert(!hexcan_gw_filter_matches(&apply.filter[0], &f));

    uint8_t command[HEXCAN_GW_PACKET], answer[HEXCAN_GW_PACKET];
    canview_uart_stream_t rx, tx;
    hexcan_gw_cache_t cache = {0};
    mock_t mock = {0};
    canview_wire_view_t view = decode(&rx, command, hexcan_gw_encode(7,8,&apply,command));
    assert(view.payload_size == HEXCAN_GW_REQUEST_BYTES);
    canview_wire_view_t invalid = view;
    --invalid.payload_size;
    assert(!hexcan_gw_reply(&cache,7,8,&invalid,handler,&mock,answer) && !mock.called);
    size_t n = hexcan_gw_reply(&cache,7,8,&view,handler,&mock,answer);
    assert(n && mock.called == 1 && mock.got.filter[0].rule[0].mask == 0x7f0);
    assert(mock.got.filter[1].mode == HEXCAN_GW_FILTER_OFF);
    hexcan_gw_result_t result;
    view = decode(&tx,answer,n);
    assert(hexcan_gw_accept(&view,7,8,HEXCAN_GW_APPLY,&result) && result.filters_active);
    assert(result.filtered[1]==702 && result.port[0].rx_lost==0xfedcedba && result.frames[2].len==64);
    --view.payload_size;
    assert(!hexcan_gw_accept(&view,7,8,HEXCAN_GW_APPLY,&result));

    apply.filter[0].rule[0].mask = 0x800;
    assert(!hexcan_gw_encode(7,9,&apply,command));
}

static void filter_matrix(void)
{
    enum {
        CLASSIC_RX = 1U << 0,
        EXT_ANY = 1U << 1,
        FD_RX = 1U << 2,
        BRS_ECHO = 1U << 3,
        RTR_ANY = 1U << 4,
        DATA_ANY = 1U << 5
    };
    static const hexcan_gw_filter_rule_t rules[] = {
        {.id = 0x590, .mask = 0x7f0, .flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_RTR,
         .origin = HEXCAN_GW_ORIGIN_RX},
        {.id = 0x593, .mask = 0x1fffffff, .flags = HEXCAN_GW_IDE, .flag_mask = HEXCAN_GW_IDE},
        {.flags = HEXCAN_GW_FD, .flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_FD, .origin = HEXCAN_GW_ORIGIN_RX},
        {.flags = HEXCAN_GW_FD | HEXCAN_GW_BRS, .flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_BRS,
         .origin = HEXCAN_GW_ORIGIN_ECHO},
        {.flags = HEXCAN_GW_RTR, .flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_RTR},
        {.flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_RTR}
    };
    static const struct {
        uint32_t id;
        uint8_t flags, len, origin, accepted;
    } samples[] = {
        {0x590, 0, 0, HEXCAN_GW_RAW, CLASSIC_RX | DATA_ANY},
        {0x59f, 0, 8, HEXCAN_GW_RAW, CLASSIC_RX | DATA_ANY},
        {0x58f, 0, 8, HEXCAN_GW_RAW, DATA_ANY},
        {0x5a0, 0, 8, HEXCAN_GW_RAW, DATA_ANY},
        {0x593, 0, 8, HEXCAN_GW_ECHO, DATA_ANY},
        {0x593, HEXCAN_GW_IDE, 8, HEXCAN_GW_RAW, EXT_ANY},
        {0x593, HEXCAN_GW_IDE | HEXCAN_GW_RTR, 8, HEXCAN_GW_ECHO, EXT_ANY},
        {0x800, HEXCAN_GW_IDE, 8, HEXCAN_GW_RAW, 0},
        {0x10000593, HEXCAN_GW_IDE, 8, HEXCAN_GW_RAW, 0},
        {0x1fffffff, HEXCAN_GW_IDE, 8, HEXCAN_GW_RAW, 0},
        {0x593, HEXCAN_GW_RTR, 8, HEXCAN_GW_ECHO, RTR_ANY},
        {0x593, HEXCAN_GW_FD, 12, HEXCAN_GW_RAW, FD_RX | DATA_ANY},
        {0x593, HEXCAN_GW_FD, 12, HEXCAN_GW_ECHO, DATA_ANY},
        {0x593, HEXCAN_GW_FD | HEXCAN_GW_BRS, 64, HEXCAN_GW_RAW, FD_RX | DATA_ANY},
        {0x593, HEXCAN_GW_FD | HEXCAN_GW_BRS | HEXCAN_GW_ESI, 64, HEXCAN_GW_ECHO, BRS_ECHO | DATA_ANY},
        {0x593, HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_BRS, 64, HEXCAN_GW_ECHO, EXT_ANY}
    };
    const hexcan_gw_filter_t all = {.mode = HEXCAN_GW_FILTER_ALL};
    const hexcan_gw_filter_t off = {.mode = HEXCAN_GW_FILTER_OFF};
    hexcan_gw_filter_t combined = {.mode = HEXCAN_GW_FILTER_MATCH, .count = HEXCAN_GW_FILTER_RULES};
    memcpy(combined.rule, rules, sizeof(combined.rule));
    assert(hexcan_gw_filter_valid(&combined));
    for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
        const hexcan_gw_frame_t frame = {
            .id = samples[i].id, .flags = samples[i].flags, .len = samples[i].len, .origin = samples[i].origin
        };
        assert(hexcan_gw_frame_valid(&frame));
        assert(hexcan_gw_filter_matches(&all, &frame));
        assert(!hexcan_gw_filter_matches(&off, &frame));
        assert(hexcan_gw_filter_matches(&combined, &frame) == ((samples[i].accepted & 0x0fU) != 0));
        for (unsigned r = 0; r < sizeof(rules) / sizeof(rules[0]); ++r) {
            const hexcan_gw_filter_t filter = {.mode = HEXCAN_GW_FILTER_MATCH, .count = 1, .rule = {rules[r]}};
            assert(hexcan_gw_filter_valid(&filter));
            assert(hexcan_gw_filter_matches(&filter, &frame) == ((samples[i].accepted & (1U << r)) != 0));
        }
    }

    const hexcan_gw_filter_t range = {.mode = HEXCAN_GW_FILTER_MATCH, .count = 1, .rule = {rules[0]}};
    for (uint32_t id = 0; id <= 0x7ff; ++id) {
        const hexcan_gw_frame_t frame = {.id = id, .len = 8};
        assert(hexcan_gw_filter_matches(&range, &frame) == (id >= 0x590 && id <= 0x59f));
    }

    const hexcan_gw_filter_t ext_max = {.mode = HEXCAN_GW_FILTER_MATCH, .count = 1,
        .rule = {{.id = 0x1fffffff, .mask = 0x1fffffff, .flags = HEXCAN_GW_IDE, .flag_mask = HEXCAN_GW_IDE}}};
    const hexcan_gw_frame_t frame = {.id = 0x1fffffff, .flags = HEXCAN_GW_IDE, .len = 8};
    assert(hexcan_gw_filter_valid(&ext_max) && hexcan_gw_filter_matches(&ext_max, &frame));
    combined.count++;
    assert(!hexcan_gw_filter_valid(&combined));
    combined.count = 0;
    assert(!hexcan_gw_filter_valid(&combined));
    combined = range;
    combined.rule[0].flag_mask &= (uint8_t)~HEXCAN_GW_IDE;
    assert(!hexcan_gw_filter_valid(&combined));
    combined = range;
    combined.rule[0].flag_mask |= HEXCAN_GW_ESI;
    assert(!hexcan_gw_filter_valid(&combined));
    combined = range;
    combined.rule[0].origin = HEXCAN_GW_ORIGIN_ECHO + 1U;
    assert(!hexcan_gw_filter_valid(&combined));
    printf("2,048 standard IDs, %zu frame variants and invalid filter configurations OK\n",
           sizeof(samples) / sizeof(samples[0]));
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "filter-matrix") == 0) {
        filter_matrix();
        return 0;
    }
    assert(argc == 1);
    policy(); wire(); filter_wire(); puts("six-port policy, CAN FD/RTR, provenance, replay and accounting OK"); return 0;
}
