#include "addon_io.h"
#include "addon_gateway_io.h"
#include "detect.h"
#include "gateway.h"
#include "runtime.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static uint32_t now, queued[3], received[3];
static hexcan_ids_port_t inventory[HEXCAN_IDS_PORTS];
static uint8_t modes, allowed=7, busy, faults;
static addon_timing_t programmed[3];
static bool incoming[3];
static hexcan_gw_frame_t frames[3], last[3];
uint32_t addon_io_now_ms(void) { return now; }
uint8_t addon_io_modes(void) { return modes; }
bool addon_io_set_modes(uint8_t mask) { modes=(mask&~allowed) ? 0 : mask; return modes==mask; }
uint32_t addon_io_gateway_tx_lost(uint8_t i) { (void)i; return 0; }
bool addon_io_gateway_barrier(uint32_t lost[3])
{
    for (unsigned i=0;i<3;i++) { lost[i]=incoming[i]; incoming[i]=false; }
    modes=0; busy=0; return true;
}
bool addon_io_retime(uint8_t i,const addon_timing_t *t)
{ assert(i<3 && !(modes&(1U<<i))); programmed[i]=*t; return true; }
bool addon_io_gateway_receive(uint8_t i,hexcan_gw_frame_t *f,uint32_t *lost,bool *error)
{
    *lost=0; *error=(faults&(1U<<i))!=0;
    if (!incoming[i]) { return false; }
    *f=frames[i]; incoming[i]=false; ++received[i];
    if (f->origin == HEXCAN_GW_RAW) {
        hexcan_ids_record(&inventory[i], f->id, (f->flags & HEXCAN_GW_IDE) != 0, false);
    }
    return true;
}
uint8_t addon_io_gateway_send(uint8_t i,const hexcan_gw_frame_t *f)
{
    assert(i<3 && (modes&(1U<<i))); if (busy&(1U<<i)) { return HEXCAN_GW_BUSY; }
    ++queued[i]; last[i]=*f; return HEXCAN_GW_QUEUED;
}
static hexcan_gw_request_t profile;
static hexcan_gw_result_t request(hexcan_gw_request_t r)
{
    hexcan_gw_result_t out={.op=r.op,.slot=r.slot,.status=HEXCAN_GW_REFUSED};
    addon_gateway_command(NULL,&r,&out); return out;
}
static hexcan_gw_result_t operation(uint8_t op,uint32_t gen)
{ return request((hexcan_gw_request_t){.op=op,.generation=gen}); }
static void input(unsigned i,uint8_t flags,uint8_t len,bool echo)
{
    incoming[i]=true;
    frames[i]=(hexcan_gw_frame_t){.id=0x1abcde,.flags=flags|HEXCAN_GW_IDE,.len=len,.origin=echo,.time_us=now*1000U,.port=i};
    for(unsigned j=0;j<len;++j) {frames[i].data[j]=(uint8_t)j;}
}
static void tick(uint32_t ms) { now+=ms; assert(addon_gateway_service(now)); }
static void policies(void)
{
    hexcan_gw_defaults(&profile.config); profile.op=HEXCAN_GW_APPLY; profile.generation=1;
    for(unsigned i=0;i<2;i++) {
        profile.config.port[i]=(hexcan_gw_port_t){.nominal_bps=500000,.data_bps=2000000,.mode=HEXCAN_GW_RW,.format=HEXCAN_GW_FORMAT_BRS};
    }
    profile.config.routes[0]=2; profile.config.routes[1]=1;
    profile.config.routes[3]=1;
    assert(request(profile).status==HEXCAN_GW_OK && modes==3);
    input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,64,false); tick(1);
    assert(queued[1]==1 && last[1].len==64 && last[1].data[63]==63 && last[1].port==0);
    input(1,HEXCAN_GW_FD,12,true); tick(1); assert(!queued[0]);
    hexcan_gw_result_t snapshot=operation(HEXCAN_GW_POLL,1);
    assert(snapshot.count==2 && snapshot.frames[0].port==0 && snapshot.frames[1].origin==HEXCAN_GW_ECHO);
    hexcan_gw_request_t cross={.op=HEXCAN_GW_TX,.dest=0,.generation=1,.frame={.port=3,.id=0x221,.len=8}};
    assert(request(cross).status==HEXCAN_GW_QUEUED && queued[0]==1);
    cross.frame.origin=HEXCAN_GW_ECHO; assert(request(cross).status==HEXCAN_GW_REFUSED);
    cross.frame.origin=HEXCAN_GW_RAW; cross.frame.port=1; assert(request(cross).status==HEXCAN_GW_REFUSED);
    cross.op=HEXCAN_GW_SEND; cross.frame.port=0; cross.frame.flags=HEXCAN_GW_FD|HEXCAN_GW_BRS; cross.frame.len=64;
    assert(request(cross).status==HEXCAN_GW_QUEUED); cross.frame.flags|=HEXCAN_GW_ESI;
    assert(request(cross).status==HEXCAN_GW_REFUSED); cross.generation=2; assert(request(cross).status==HEXCAN_GW_REFUSED);
    busy=2; input(0,0,8,false); tick(1); tick(32); busy=0; tick(1); assert(queued[1]==1);
    assert(operation(HEXCAN_GW_POLL,1).port[1].tx_lost==1);
    uint32_t lost_before = operation(HEXCAN_GW_POLL,1).port[1].rx_lost;
    input(1,0,8,false); tick(1);
    tick(99);
    input(1,0,8,false); tick(1);
    snapshot = operation(HEXCAN_GW_POLL,1);
    assert(snapshot.count==1 && snapshot.frames[0].port==1 && snapshot.frames[0].time_us==(now-1)*1000U);
    assert(snapshot.port[1].rx_lost==lost_before+1 && !snapshot.port[0].rx_lost);
    input(0,0,8,false); busy=2; tick(1); assert(operation(HEXCAN_GW_STOP,0).status==HEXCAN_GW_OK);
    assert(!modes && !addon_gateway_active()); assert(request(profile).status==HEXCAN_GW_REFUSED);
    profile.generation=2; assert(request(profile).status==HEXCAN_GW_OK); assert(queued[1]==1);
    tick(299); assert(modes==3); assert(operation(HEXCAN_GW_POLL,0).status==HEXCAN_GW_OK); tick(1); assert(!modes);
    profile.generation=3; allowed=1; assert(request(profile).status==HEXCAN_GW_REFUSED && !modes); allowed=7;
}
static void automatic(void)
{
    hexcan_gw_defaults(&profile.config); profile.generation=4;
    profile.config.port[0]=(hexcan_gw_port_t){.format=HEXCAN_GW_FORMAT_AUTO};
    assert(request(profile).status==HEXCAN_GW_OK);
    for (unsigned i=0;i<500 && operation(HEXCAN_GW_POLL,4).port[0].data_bps!=2000000;i++) {
        if(programmed[0].nominal==500000 && programmed[0].data==2000000) { input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,12,false); }
        tick(25);
    }
    hexcan_gw_status_t s=operation(HEXCAN_GW_POLL,4).port[0];
    assert(s.state==HEXCAN_GW_LOCKED && s.nominal_bps==500000 && s.data_bps==2000000 && s.mode==HEXCAN_GW_RO);
    input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,12,false); /* queued before STOP: barrier must discard */
    assert(operation(HEXCAN_GW_STOP,0).status==HEXCAN_GW_OK);
    profile.generation=5; profile.config.port[0].mode=HEXCAN_GW_RW;
    uint32_t before = received[1];
    input(1,0,8,false);
    tick(10); assert(received[1] == before + 1); assert(request(profile).status==HEXCAN_GW_REFUSED && !modes);
    for(unsigned i=0;i<3;++i) { input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,12,true);tick(10); }
    assert(request(profile).status==HEXCAN_GW_REFUSED);
    for(unsigned i=0;i<2;++i) { input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,12,false);tick(10); }
    assert(request(profile).status==HEXCAN_GW_REFUSED);
    input(0,HEXCAN_GW_FD|HEXCAN_GW_BRS,12,false);tick(10);
    assert(request(profile).status==HEXCAN_GW_OK && modes==1);
    assert(operation(HEXCAN_GW_STOP,0).status==HEXCAN_GW_OK); tick(1501);
    profile.generation=6; assert(request(profile).status==HEXCAN_GW_REFUSED && !modes);
}
static void detector_evidence(void)
{
    addon_detect_t d; hexcan_gw_status_t s={0};
    hexcan_gw_port_t req={.format=HEXCAN_GW_FORMAT_AUTO};
    uint32_t t=UINT32_MAX-1000U;
    addon_detect_start(&d,0,&req,t);
    for(unsigned i=0;i<12;++i) { t+=180; (void)addon_detect_step(&d,t); }
    addon_detect_status(&d,&s); assert(s.state==HEXCAN_GW_SCANNING && !s.nominal_bps && !s.observed);
    for(unsigned i=0;i<12;++i) {
        bool seen=d.programmed.nominal==500000 || d.programmed.nominal==250000;
        if (seen) { for(unsigned j=0;j<3;++j) {addon_detect_observe(&d,0,t);} }
        t+=180; (void)addon_detect_step(&d,t);
    }
    addon_detect_status(&d,&s); assert(s.state==HEXCAN_GW_AMBIGUOUS && !addon_detect_armable(&d));
    for(unsigned i=0;i<12;++i) {
        if(d.programmed.nominal==250000) {for(unsigned j=0;j<3;++j) {addon_detect_observe(&d,0,t);} }
        t+=180; (void)addon_detect_step(&d,t);
    }
    addon_detect_status(&d,&s); assert(s.state==HEXCAN_GW_LOCKED && s.nominal_bps==250000 && !s.data_bps);
    assert(s.format==HEXCAN_GW_FORMAT_CLASSIC && !addon_detect_armable(&d));
    for(unsigned i=0;i<3;++i) {
        for(unsigned j=0;j<3;++j) {addon_detect_observe(&d,HEXCAN_GW_FD,t);}
        t+=180; (void)addon_detect_step(&d,t);
    }
    addon_detect_status(&d,&s); assert(!s.data_bps && s.format==HEXCAN_GW_FORMAT_FD);
    for(unsigned i=0;i<3;++i) {
        for(unsigned j=0;j<3;++j) {addon_detect_observe(&d,HEXCAN_GW_FD|HEXCAN_GW_BRS,t);}
        t+=180; (void)addon_detect_step(&d,t);
    }
    addon_detect_status(&d,&s); assert(s.state==HEXCAN_GW_AMBIGUOUS && !s.data_bps);
    t+=3000; (void)addon_detect_step(&d,t); addon_detect_status(&d,&s);
    assert(s.state==HEXCAN_GW_SCANNING && !s.nominal_bps);
    req=(hexcan_gw_port_t){.format=HEXCAN_GW_FORMAT_CLASSIC}; addon_detect_start(&d,2,&req,t);
    for(unsigned i=0;i<3;++i) {
        if(d.programmed.nominal==50000) {for(unsigned j=0;j<3;++j) {addon_detect_observe(&d,0,t);} }
        t+=180; (void)addon_detect_step(&d,t);
    }
    addon_detect_status(&d,&s); assert(s.state==HEXCAN_GW_LOCKED && s.nominal_bps==50000 && addon_detect_armable(&d));
    addon_detect_error(&d); assert(addon_detect_step(&d,++t)); assert(!addon_detect_armable(&d));
}
/* Run the real UART foreground loop and both challenge-bound codecs. */
static canview_uart_stream_t controller;
static uint8_t serial[HEXCAN_GW_PACKET];
static size_t serial_size, serial_pos;
static unsigned phase, loops, legacy_submissions;
static uint32_t token=0x12345600U, seq, started_wait;
static bool done, drained_legacy;
static void poll(void) { serial_size=hexcan_slot_poll(++token,serial); serial_pos=0; assert(serial_size); }
static void gw_request(const hexcan_gw_request_t *r)
{ serial_size=hexcan_gw_encode(token,seq,r,serial); serial_pos=0; assert(serial_size); }
const hexcan_ids_port_t *addon_io_ids(void) { return inventory; }
bool addon_io_start(void)
{
    memset(inventory, 0, sizeof(inventory));
    hexcan_ids_record(&inventory[1], 0x007, true, true);
    poll();
    return true;
}
void addon_io_watchdog_progress(void) {}
void addon_io_idle(void) {}
void addon_io_stop(void) { modes=0; }
bool addon_io_loopback(void) { return false; }
bool addon_io_seed(uint32_t *seed) { *seed=0x6819; return true; }
void addon_io_capture(hexcan_slot_queue_t *q)
{
    assert(!q);
    if (!drained_legacy) {
        drained_legacy = true;
        hexcan_ids_record(&inventory[1], 0x007, false, false);
    }
}
bool addon_io_send(const canview_wire_can_record_t *r) { (void)r; ++legacy_submissions; return true; }
int32_t addon_io_read(void) { return serial_pos<serial_size ? serial[serial_pos++] : -1; }
bool addon_io_service(void)
{
    if(++loops%20==0) { ++now; }
    assert(loops<100000);
    if(phase==4 && (uint32_t)(now-started_wait)>=60) { phase=5; poll(); }
    return !done;
}
bool addon_io_write(uint8_t b)
{
    canview_wire_view_t v;
    if (canview_uart_stream_feed(&controller,b,&v)!=CANVIEW_OK) { return true; }
    if (v.header.message_type==HEXCAN_SLOT_SNAPSHOT) {
        assert(v.header.correlation_id==token); seq=v.header.sequence;
        canview_wire_can_batch_t batch;
        bool loopback;
        assert(hexcan_slot_accept(&v,token,&loopback,&batch) && !batch.count && !loopback);
        if (phase==0) {
            serial_size=hexcan_ids_request(token,seq,1,0,serial); serial_pos=0; assert(serial_size);
        }
        else if (phase==3) {
            hexcan_gw_request_t manual={.op=HEXCAN_GW_SEND,.generation=profile.generation,.dest=1,
                .frame={.port=1,.flags=HEXCAN_GW_FD|HEXCAN_GW_BRS,.len=64,.id=0x456}};
            gw_request(&manual);
        } else if(phase==5) {
            if((uint32_t)(now-started_wait)<340) { poll(); }
            else { phase=6; hexcan_gw_request_t q={.op=HEXCAN_GW_POLL}; gw_request(&q); }
        } else { assert(0); }
    } else if (v.header.message_type==HEXCAN_IDS_RESULT) {
        hexcan_ids_page_t page;
        assert((phase==0 || phase==7) && hexcan_ids_accept(&v,token,seq,1,0,&page));
        assert(page.count==2 && page.next==HEXCAN_IDS_END && page.boot==0x6819);
        assert(page.entries[0]==(HEXCAN_IDS_RX|7U) && page.entries[1]==(HEXCAN_IDS_TX|HEXCAN_IDS_EXT|7U));
        if (phase==0) {
            assert(!modes);
            phase=1; gw_request(&profile);
        } else {
            assert(modes==2);
            hexcan_slot_command_t command={.op=HEXCAN_SLOT_SET_MODE,.rw_mask=7};
            serial_size=hexcan_slot_command_encode(token,seq,&command,serial); serial_pos=0;
            phase=4;
        }
    } else {
        hexcan_gw_result_t out;
        if(phase==1 || phase==2) {
            assert(hexcan_gw_accept(&v,token,seq,HEXCAN_GW_APPLY,&out) && out.status==HEXCAN_GW_OK && modes==2);
            if(phase==1) { phase=2; gw_request(&profile); } /* duplicate APPLY must replay */
            else { phase=3; poll(); }
        } else if(phase==3) {
            assert(hexcan_gw_accept(&v,token,seq,HEXCAN_GW_SEND,&out) && out.status==HEXCAN_GW_QUEUED);
            serial_size=hexcan_ids_request(token,seq,1,0,serial); serial_pos=0; assert(serial_size);
            started_wait=now; phase=7;
        } else if(phase==6) {
            assert(hexcan_gw_accept(&v,token,seq,HEXCAN_GW_POLL,&out) && !out.generation && !modes);
            done=true;
        } else { assert(0); } /* legacy mutation on consumed GW ticket must not reply */
    }
    return true;
}
static void serial_runtime(void)
{
    profile=(hexcan_gw_request_t){.op=HEXCAN_GW_APPLY,.generation=32}; hexcan_gw_defaults(&profile.config);
    profile.config.port[1]=(hexcan_gw_port_t){.mode=HEXCAN_GW_RW,.format=HEXCAN_GW_FORMAT_BRS,.nominal_bps=500000,.data_bps=2000000};
    addon_runtime_run(); assert(done && drained_legacy && !legacy_submissions && !modes);
}
static void spi_filter(void)
{
    hexcan_gw_request_t apply = {.op=HEXCAN_GW_APPLY, .generation=28};
    hexcan_gw_defaults(&apply.config);
    apply.config.port[1].mode = HEXCAN_GW_RW;
    apply.config.port[3].mode = HEXCAN_GW_RW;
    apply.config.routes[0] = 1U << 1;
    apply.config.routes[2] = 1U << 3;
    apply.filter[0] = (hexcan_gw_filter_t){.mode=HEXCAN_GW_FILTER_MATCH, .count=2,
        .rule={{.id=0x593, .mask=0x7ff, .flag_mask=HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_RTR,
                .origin=HEXCAN_GW_ORIGIN_RX},
               {.id=0x7de, .mask=0x7ff, .flag_mask=HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_RTR,
                .origin=HEXCAN_GW_ORIGIN_RX}}};
    apply.filter[2].mode = HEXCAN_GW_FILTER_OFF;
    assert(request(apply).filters_active);
    uint32_t before = queued[1];
    hexcan_gw_result_t initial = operation(HEXCAN_GW_POLL, 28);

    input(0,0,8,false); frames[0].flags=0; frames[0].id=0x123; tick(1);
    assert(queued[1] == before + 1 && last[1].id == 0x123);
    hexcan_gw_result_t result = operation(HEXCAN_GW_POLL,28);
    assert(!result.count && result.filtered[0] == 1 && result.port[0].rx_lost == initial.port[0].rx_lost);
    hexcan_ids_page_t ids;
    assert(hexcan_ids_snapshot(inventory,0,0x123,1,&ids) && ids.count && ids.entries[0] == (HEXCAN_IDS_RX | 0x123));

    input(0,0,6,false); frames[0].flags=0; frames[0].id=0x593;
    input(2,0,8,false); frames[2].flags=0; frames[2].id=0x321; tick(1);
    result = operation(HEXCAN_GW_POLL,28);
    assert(result.count == 2 && result.frames[0].id == 0x321 && result.frames[1].id == 0x593);
    assert(result.filtered[2] == 0 && queued[1] == before + 2);

    input(0,0,8,false); frames[0].flags=0; frames[0].id=0x7de; tick(1);
    assert(operation(HEXCAN_GW_POLL,28).count == 1);
    input(0,0,6,true); frames[0].id=0x593; frames[0].flags=0; tick(1);
    assert(operation(HEXCAN_GW_POLL,28).filtered[0] == 2 && queued[1] == before + 3);

    /* Cross-slot backlog can fill the SPI queue without blocking local forwarding. */
    for (unsigned i = 0; i < 14; ++i) {
        input(2,0,8,false); frames[2].flags=0; frames[2].id=0x321; tick(1);
    }
    before = queued[1];
    input(0,0,8,false); frames[0].flags=0; frames[0].id=0x124; tick(1);
    assert(queued[1] == before + 1 && last[1].id == 0x124);
    result = operation(HEXCAN_GW_POLL,28);
    assert(result.count == HEXCAN_GW_BATCH && result.filtered[0] == 3 &&
           result.port[2].rx_lost > initial.port[2].rx_lost);

    apply.generation = 29;
    apply.filter[2].mode = HEXCAN_GW_FILTER_ALL;
    apply.filter[0] = (hexcan_gw_filter_t){.mode=HEXCAN_GW_FILTER_OFF};
    assert(request(apply).status == HEXCAN_GW_OK);
    result = operation(HEXCAN_GW_POLL,29);
    assert(result.count == 0 && result.filtered[0] == 0);
    input(2,0,8,false); frames[2].flags=0; frames[2].id=0x321; tick(1);
    result = operation(HEXCAN_GW_POLL,29);
    assert(result.count == 1 && result.frames[0].id == 0x321); /* capture and route overlap */
    assert(operation(HEXCAN_GW_STOP,0).status == HEXCAN_GW_OK);
}

static void default_capture_off(void)
{
    hexcan_gw_request_t apply = {.op=HEXCAN_GW_APPLY, .generation=30};
    hexcan_gw_defaults(&apply.config);
    for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) { apply.filter[i].mode = HEXCAN_GW_FILTER_OFF; }
    assert(request(apply).filters_active && !modes);
    for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) {
        input(i,0,8,false);
        frames[i].id=0x510U+i;
        frames[i].flags = i == 1 ? HEXCAN_GW_IDE : 0;
    }
    tick(1);
    hexcan_gw_result_t result = operation(HEXCAN_GW_POLL,30);
    assert(result.count == 0 && !modes);
    for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) {
        assert(result.filtered[i] == 1);
        hexcan_ids_page_t page;
        assert(hexcan_ids_snapshot(inventory,(uint8_t)i,0,1,&page));
        uint32_t key = HEXCAN_IDS_RX | (0x510U+i) | (i == 1 ? HEXCAN_IDS_EXT : 0);
        bool found = false;
        for (unsigned j = 0; j < page.count; ++j) { found |= page.entries[j] == key; }
        assert(found);
    }

    apply.generation = 31;
    apply.config.port[0].format = HEXCAN_GW_FORMAT_FD;
    memset(apply.filter, 0, sizeof(apply.filter)); /* Explicit ALL. */
    assert(request(apply).status == HEXCAN_GW_OK);
    input(0, HEXCAN_GW_FD, 64, false);
    frames[0].id = 0x513;
    frames[0].flags = HEXCAN_GW_FD;
    input(1, 0, 8, false);
    input(2, HEXCAN_GW_RTR, 8, false);
    tick(1);
    result = operation(HEXCAN_GW_POLL,31);
    assert(result.count == HEXCAN_GW_SLOT_PORTS && !result.filters_active && !modes);
    assert(result.frames[0].len == 64 && result.frames[0].flags == HEXCAN_GW_FD);
    assert(result.frames[1].flags == HEXCAN_GW_IDE);
    assert(result.frames[2].flags == (HEXCAN_GW_IDE | HEXCAN_GW_RTR));
    assert(operation(HEXCAN_GW_STOP,0).status == HEXCAN_GW_OK);
}

enum { FILTER_ROUNDS = 48, BACKLOG_POLL_ROUNDS = 16, MONITOR_CAPACITY = 12 };

static void assert_filtered_inventory(void)
{
    static const uint32_t standard_ids[] = {
        0x590, 0x592, 0x593, 0x594, 0x596, 0x597, 0x598, 0x59a, 0x59b, 0x59c, 0x59e, 0x59f
    };
    hexcan_ids_page_t ids;
    assert(hexcan_ids_snapshot(inventory, 0, 0, 1, &ids) && ids.count == 16 && ids.next == HEXCAN_IDS_END);
    for (unsigned i = 0; i < 12; ++i) {
        assert(ids.entries[i] == (HEXCAN_IDS_RX | standard_ids[i]));
    }
    for (unsigned i = 0; i < 4; ++i) {
        assert(ids.entries[12 + i] == (HEXCAN_IDS_RX | HEXCAN_IDS_EXT | (0x591U + i * 4U)));
    }
    assert(hexcan_ids_snapshot(inventory, 1, 0, 1, &ids) && ids.count == 1);
    assert(ids.entries[0] == (HEXCAN_IDS_RX | 0x122U));
    assert(hexcan_ids_snapshot(inventory, 2, 0, 1, &ids) && ids.count == 1);
    assert(ids.entries[0] == (HEXCAN_IDS_RX | HEXCAN_IDS_EXT | 0x1abcdeU));
}

static void assert_observed_frame(const hexcan_gw_frame_t *actual, const hexcan_gw_frame_t *expected)
{
    assert(actual->id == expected->id && actual->port == expected->port &&
           actual->flags == expected->flags && actual->origin == expected->origin &&
           actual->len == expected->len && actual->time_us == expected->time_us);
    if (!(expected->flags & HEXCAN_GW_RTR)) {
        assert(memcmp(actual->data, expected->data, expected->len) == 0);
    }
}

static void filter_load(uint8_t slot, uint8_t filter_mode, uint32_t generation, bool backlog)
{
    static const struct {
        const char *name;
        unsigned exported;
        unsigned filtered[3], dropped[3];
    } expected[] = {
        [HEXCAN_GW_FILTER_ALL] = {"ALL", 144, {0, 0, 0}, {48, 48, 12}},
        [HEXCAN_GW_FILTER_MATCH] = {"MATCH", 60, {36, 48, 0}, {12, 0, 12}},
        [HEXCAN_GW_FILTER_OFF] = {"OFF", 48, {48, 48, 0}, {0, 0, 12}}
    };
    unsigned local = slot * HEXCAN_GW_SLOT_PORTS;
    unsigned remote = (1U - slot) * HEXCAN_GW_SLOT_PORTS;
    hexcan_gw_request_t apply = {.op = HEXCAN_GW_APPLY, .slot = slot, .generation = generation};
    hexcan_gw_defaults(&apply.config);
    for (unsigned p = local; p < local + 2; ++p) {
        apply.config.port[p].format = HEXCAN_GW_FORMAT_BRS;
        apply.config.port[p].data_bps = 2000000;
    }
    apply.config.port[local + 1].mode = HEXCAN_GW_RW;
    apply.config.port[remote].mode = HEXCAN_GW_RW;
    apply.config.routes[local] = 1U << (local + 1);
    apply.config.routes[local + 2] = 1U << remote;
    apply.filter[0].mode = filter_mode;
    if (filter_mode == HEXCAN_GW_FILTER_MATCH) {
        apply.filter[0].count = 1;
        apply.filter[0].rule[0] = (hexcan_gw_filter_rule_t){
            .id = 0x590, .mask = 0x7f0, .flag_mask = HEXCAN_GW_IDE | HEXCAN_GW_FD | HEXCAN_GW_RTR,
            .origin = HEXCAN_GW_ORIGIN_RX
        };
    }
    apply.filter[1].mode = filter_mode == HEXCAN_GW_FILTER_ALL ? HEXCAN_GW_FILTER_ALL : HEXCAN_GW_FILTER_OFF;
    apply.filter[2].mode = filter_mode == HEXCAN_GW_FILTER_OFF ? HEXCAN_GW_FILTER_OFF : HEXCAN_GW_FILTER_ALL;
    memset(inventory, 0, sizeof(inventory));
    const hexcan_gw_result_t initial = request(apply);
    assert(initial.status == HEXCAN_GW_OK && initial.generation == generation);
    assert(initial.filters_active == (filter_mode != HEXCAN_GW_FILTER_ALL));
    const uint32_t local_tx_before = queued[1];
    const hexcan_gw_request_t poll = {.op = HEXCAN_GW_POLL, .slot = slot, .generation = generation};
    hexcan_gw_result_t result = initial;
    hexcan_gw_frame_t retained[MONITOR_CAPACITY];
    unsigned retained_count = 0, exported = 0;
    const unsigned poll_rounds = backlog ? BACKLOG_POLL_ROUNDS : 1U;
    for (unsigned round = 0; round < FILTER_ROUNDS; ++round) {
        static const uint8_t hs_flags[] = {0, HEXCAN_GW_IDE, HEXCAN_GW_FD | HEXCAN_GW_BRS, HEXCAN_GW_RTR};
        unsigned variant = round % 4U;
        input(0, hs_flags[variant], variant == 2 ? 64 : 8, false);
        frames[0].flags = hs_flags[variant];
        frames[0].id = 0x590U + round % 16U;
        bool echo = (round % 2U) != 0;
        input(1, 0, 8, echo);
        frames[1].flags = 0;
        frames[1].id = echo ? 0x123U : 0x122U;
        input(2, 0, 8, false);
        for (unsigned p = 0; p < HEXCAN_GW_SLOT_PORTS; ++p) {
            frames[p].data[0] = (uint8_t)round;
        }

        /* Each burst retains the oldest twelve routed frames. Steady polls also drain captures. */
        unsigned offset = round % poll_rounds;
        if (offset < MONITOR_CAPACITY) {
            retained[retained_count] = frames[2];
            retained[retained_count++].port = (uint8_t)(local + 2);
        }
        if (!backlog) {
            if (filter_mode == HEXCAN_GW_FILTER_ALL || (filter_mode == HEXCAN_GW_FILTER_MATCH && variant == 0)) {
                retained[retained_count] = frames[0];
                retained[retained_count++].port = (uint8_t)local;
            }
            if (filter_mode == HEXCAN_GW_FILTER_ALL) {
                retained[retained_count] = frames[1];
                retained[retained_count++].port = (uint8_t)(local + 1);
            }
        }
        tick(1);
        hexcan_gw_frame_t local_bypass = frames[0];
        local_bypass.port = (uint8_t)local;
        assert(queued[1] == local_tx_before + round + 1);
        assert_observed_frame(&last[1], &local_bypass);

        if (offset + 1U == poll_rounds) {
            for (unsigned i = 0; i < retained_count;) {
                result = request(poll);
                unsigned remaining = retained_count - i;
                assert(result.status == HEXCAN_GW_OK);
                assert(result.count == (remaining < HEXCAN_GW_BATCH ? remaining : HEXCAN_GW_BATCH));
                for (unsigned j = 0; j < result.count; ++j) {
                    assert_observed_frame(&result.frames[j], &retained[i++]);
                }
                exported += result.count;
            }
            result = request(poll);
            assert(result.status == HEXCAN_GW_OK && result.count == 0);
            retained_count = 0;
        }
    }
    assert(exported == (backlog ? 36U : expected[filter_mode].exported));
    for (unsigned p = 0; p < HEXCAN_GW_SLOT_PORTS; ++p) {
        assert(result.port[p].rx_count - initial.port[p].rx_count == FILTER_ROUNDS);
        assert(result.filtered[p] == expected[filter_mode].filtered[p]);
        assert(result.port[p].rx_lost - initial.port[p].rx_lost == (backlog ? expected[filter_mode].dropped[p] : 0U));
        assert(result.port[p].tx_lost == initial.port[p].tx_lost);
    }
    assert_filtered_inventory();
    printf("slot %c %s %s: %u exported, %" PRIu32 " filtered, %" PRIu32 " lost, %" PRIu32 " local forwards\n",
           'A' + slot, expected[filter_mode].name, backlog ? "drain every 16 ms" : "drain every 1 ms", exported,
           result.filtered[0] + result.filtered[1] + result.filtered[2],
           result.port[0].rx_lost + result.port[1].rx_lost + result.port[2].rx_lost -
               (initial.port[0].rx_lost + initial.port[1].rx_lost + initial.port[2].rx_lost),
           queued[1] - local_tx_before);
    hexcan_gw_request_t stop = {.op = HEXCAN_GW_STOP, .slot = slot};
    assert(request(stop).status == HEXCAN_GW_OK);
}

int main(int argc, char **argv)
{
    if (argc == 2 && (strcmp(argv[1], "filter-steady") == 0 || strcmp(argv[1], "filter-backlog") == 0)) {
        bool backlog = strcmp(argv[1], "filter-backlog") == 0;
        uint32_t generation = 1;
        for (uint8_t slot = 0; slot < 2; ++slot) {
            for (uint8_t mode = HEXCAN_GW_FILTER_ALL; mode <= HEXCAN_GW_FILTER_OFF; ++mode) {
                filter_load(slot, mode, generation++, backlog);
            }
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "health")) {
        hexcan_gw_defaults(&profile.config);
        profile.op=HEXCAN_GW_APPLY;
        profile.generation=1;
        profile.config.port[0]=(hexcan_gw_port_t){.format=HEXCAN_GW_FORMAT_AUTO};
        assert(request(profile).status==HEXCAN_GW_OK);
        faults=1;
        tick(1);
        hexcan_slot_health_t h;
        addon_gateway_health(&h);
        assert(!h.first_fault);
        assert(addon_gateway_timeout());
        addon_gateway_health(&h);
        assert(h.first_fault == 3 && !addon_gateway_active());
        return 0;
    }
    assert(argc == 1);
    policies();
    automatic();
    detector_evidence();
    spi_filter();
    default_capture_off();
    serial_runtime();
    return 0;
}
