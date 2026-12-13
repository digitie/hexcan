#include "gateway.h"
#include "addon_gateway_io.h"
#include "detect.h"
#include "addon_io.h"
#include <string.h>

enum { PORTS=3, RX_DEPTH=12, TX_DEPTH=3, MONITOR_MAX_MS=100, LEASE_MS=300, FORWARD_MS=30, RECHECK_MS=1500 };
typedef struct { hexcan_gw_frame_t frame; uint32_t queued; } pending_t;
typedef struct { pending_t entry[TX_DEPTH]; uint8_t head,count; } pending_queue_t;
static struct {
    hexcan_gw_config_t config;
    addon_detect_t detector[PORTS];
    hexcan_gw_status_t stats[PORTS];
    pending_t rx[RX_DEPTH];
    uint8_t order[RX_DEPTH]; /* Route FIFO, capture FIFO, then free indices. */
    pending_queue_t tx[PORTS];
    hexcan_gw_filter_t filter[PORTS];
    uint32_t filtered[PORTS];
    bool filters_active;
    uint32_t generation, retired, renewed, stopped;
    uint8_t slot, mask, route_count, rx_count, recheck, samples[PORTS];
    bool fault, reported_fault;
} gateway;
static hexcan_slot_health_t health;
static uint32_t last_service;

static void first_fault(uint32_t code)
{
    if (!health.first_fault) { health.first_fault = code; }
}

void addon_gateway_health(hexcan_slot_health_t *out)
{
#ifdef HEXCAN_STACK_MARK
    health.stack_free = addon_io_stack_free();
    if (health.stack_free < 512U) { first_fault(1); }
#endif
    health.generation = gateway.generation;
    for (unsigned i = 0; i < PORTS; ++i) { health.port[i].tx_depth = gateway.tx[i].count; }
    *out = health;
}

static const addon_timing_t defaults[PORTS]={{500000,0,HEXCAN_GW_FORMAT_CLASSIC},
    {500000,0,HEXCAN_GW_FORMAT_CLASSIC},{125000,0,HEXCAN_GW_FORMAT_CLASSIC}};

bool addon_gateway_active(void) { return gateway.generation!=0; }
#ifdef HEXCAN_PARK_POWER
void addon_gateway_power_lost(void)
{
    uint32_t retired=gateway.generation ? gateway.generation : gateway.retired;
    memset(&gateway,0,sizeof(gateway));
    gateway.retired=retired;
    for (unsigned i = 0; i < PORTS; ++i) { health.port[i].rx_depth = 0; }
}
#endif
static void clear_queues(void)
{
    for(uint8_t i=0;i<PORTS;++i) { gateway.stats[i].tx_lost+=gateway.tx[i].count; }
    for(uint8_t j=0;j<gateway.rx_count;++j) {
        const hexcan_gw_frame_t *f=&gateway.rx[gateway.order[j]].frame;
        ++gateway.stats[f->port%PORTS].rx_lost;
    }
    for (unsigned i = 0; i < PORTS; ++i) { health.port[i].rx_depth = 0; }
    memset(gateway.tx,0,sizeof(gateway.tx)); gateway.route_count=0; gateway.rx_count=0;
    for (uint8_t j = 0; j < RX_DEPTH; ++j) { gateway.order[j] = j; }
}
bool addon_gateway_observing(void) { return addon_gateway_active() || gateway.recheck; }
/* Restore the original independent Classic monitor before any legacy control. */
bool addon_gateway_legacy(void)
{
    gateway.recheck=0;
    for (uint8_t i=0;i<PORTS;++i) {
        if (!addon_io_retime(i,&defaults[i])) { gateway.fault=true; return false; }
    }
    return true;
}
bool addon_gateway_timeout(void)
{
    first_fault(3);
    return addon_gateway_stop();
}

bool addon_gateway_stop(void)
{
    uint32_t now=addon_io_now_ms();
    memset(gateway.samples,0,sizeof(gateway.samples));
    if (gateway.generation) {
        gateway.retired=gateway.generation; gateway.recheck=0; gateway.stopped=now;
        if (addon_io_modes()==gateway.mask) {
            for(uint8_t i=0;i<PORTS;++i) {
                const addon_detect_t *d=&gateway.detector[i];
                if (d->automatic && addon_detect_armable(d) && !d->tainted && (uint32_t)(now-d->last_rx)<2500U) {
                    gateway.recheck|=(uint8_t)(1U<<i);
                }
            }
        }
    }
    gateway.generation=0; gateway.mask=0;
    clear_queues();
    uint32_t lost[PORTS];
    if (!addon_io_gateway_barrier(lost)) { gateway.fault=true; return false; }
    for (uint8_t i=0;i<PORTS;++i) { gateway.stats[i].rx_lost+=lost[i]; }
    return gateway.recheck || addon_gateway_legacy();
}
static bool recheck(uint32_t now)
{
    if (!gateway.recheck) { return !gateway.fault; }
    for (uint8_t i=0;i<PORTS;++i) {
        uint8_t bit=(uint8_t)(1U<<i);
        /* Legacy capture is suspended during recheck, so drain every port for ID observation. */
        uint32_t loss=0; bool error=false; hexcan_gw_frame_t f;
        bool received=addon_io_gateway_receive(i,&f,&loss,&error);
        gateway.stats[i].rx_lost+=loss;
        if (received) { ++gateway.stats[i].rx_count; ++gateway.stats[i].rx_lost; }
        if (error || loss) { gateway.recheck&=(uint8_t)~bit; }
        else if ((gateway.recheck&bit) && received && f.origin==HEXCAN_GW_RAW &&
                 (!gateway.detector[i].data || (f.flags&HEXCAN_GW_BRS))) {
            if (gateway.samples[i]<3) { ++gateway.samples[i]; }
            addon_detect_observe(&gateway.detector[i],f.flags,now);
        }
    }
    return (gateway.recheck && (uint32_t)(now-gateway.stopped)<RECHECK_MS) || addon_gateway_legacy();
}
static bool same_timing(const hexcan_gw_port_t *a,const hexcan_gw_port_t *b)
{ return a->nominal_bps==b->nominal_bps && a->data_bps==b->data_bps && a->format==b->format; }
static bool apply(const hexcan_gw_request_t *r,uint32_t now)
{
    if (!r->generation || r->generation==gateway.retired || r->generation==gateway.generation ||
        !hexcan_gw_config_valid(&r->config) || (gateway.generation && gateway.slot!=r->slot)) { return false; }
    for (unsigned i = 0; i < PORTS; ++i) {
        if (!hexcan_gw_filter_valid(&r->filter[i])) { return false; }
    }
    addon_detect_t plans[PORTS];
    uint8_t mask=0;
    for(uint8_t i=0;i<PORTS;++i) {
        const hexcan_gw_port_t *p=&r->config.port[r->slot*PORTS+i];
        bool witnessed=(gateway.recheck&(1U<<i)) && gateway.samples[i]>=3 &&
                        (uint32_t)(now-gateway.stopped)<RECHECK_MS && gateway.slot==r->slot;
        if ((gateway.generation || witnessed) && same_timing(p,&gateway.detector[i].request)) { plans[i]=gateway.detector[i]; }
        else { addon_detect_start(&plans[i],i,p,now); }
        if (p->mode==HEXCAN_GW_RW) {
            if (!addon_detect_armable(&plans[i]) || (plans[i].automatic &&
                ((uint32_t)(now-plans[i].last_rx)>=2500U || plans[i].tainted ||
                 (plans[i].data && (uint32_t)(now-plans[i].last_brs)>=2500U)))) { return false; }
            mask|=(uint8_t)(1U<<i);
        }
    }
    if (!addon_io_set_modes(0)) { (void)addon_gateway_stop(); return false; }
    for(uint8_t i=0;i<PORTS;++i) {
        if (!addon_io_retime(i,&plans[i].programmed)) { (void)addon_gateway_stop(); return false; }
    }
    if (!addon_io_set_modes(mask)) { (void)addon_gateway_stop(); return false; }
    if (gateway.generation) { gateway.retired=gateway.generation; }
    gateway.config=r->config; gateway.slot=r->slot; gateway.mask=mask;
    memcpy(gateway.detector,plans,sizeof(plans)); clear_queues();
    memcpy(gateway.filter, r->filter, sizeof(gateway.filter));
    memset(gateway.filtered, 0, sizeof(gateway.filtered));
    gateway.filters_active = hexcan_gw_filters_enabled(gateway.filter);
    last_service = now;
    gateway.generation=r->generation; gateway.renewed=now; gateway.fault=gateway.reported_fault=false; gateway.recheck=0;
    return true;
}
enum removal { DELIVERED, EXPIRED, EVICTED };
static void remove_rx(uint8_t position, enum removal reason)
{
    uint8_t index = gateway.order[position];
    unsigned port = gateway.rx[index].frame.port % PORTS;
    --health.port[port].rx_depth;
    if (reason != DELIVERED) { ++gateway.stats[port].rx_lost; }
    if (reason == EXPIRED) { ++health.port[port].expired; }
    if (reason == EVICTED) { ++health.port[port].evicted; }
    if (position < gateway.route_count) { --gateway.route_count; }
    --gateway.rx_count;
    memmove(&gateway.order[position], &gateway.order[position + 1], gateway.rx_count - position);
    gateway.order[gateway.rx_count] = index;
}

static void monitor(const hexcan_gw_frame_t *frame, uint8_t port, uint32_t now, bool route)
{
    /* Only the foreground worker owns the queue. Move indices, never FD payloads. */
    if (gateway.rx_count == RX_DEPTH) {
        if (now - gateway.rx[gateway.order[0]].queued >= MONITOR_MAX_MS) {
            remove_rx(0, EXPIRED);
        } else if (gateway.route_count < RX_DEPTH &&
                   now - gateway.rx[gateway.order[gateway.route_count]].queued >= MONITOR_MAX_MS) {
            remove_rx(gateway.route_count, EXPIRED);
        }
    }
    if (gateway.rx_count == RX_DEPTH) {
        if (!route || gateway.route_count == RX_DEPTH) {
            ++health.port[port].rx_full;
            ++gateway.stats[port].rx_lost;
            return;
        }
        remove_rx(gateway.route_count, EVICTED);
    }
    uint8_t index = gateway.order[gateway.rx_count];
    gateway.rx[index] = (pending_t){.frame = *frame, .queued = now};
    if (route) {
        uint8_t position = gateway.route_count++;
        memmove(&gateway.order[position + 1], &gateway.order[position], gateway.rx_count - position);
        gateway.order[position] = index;
    }
    ++gateway.rx_count;
    hexcan_port_health_t *h = &health.port[port];
    if (++h->rx_depth > h->rx_peak) { h->rx_peak = h->rx_depth; }
}
static uint8_t submit(uint8_t i,const hexcan_gw_frame_t *f)
{
    uint8_t result=addon_io_gateway_send(i,f);
    if (result==HEXCAN_GW_QUEUED) { ++gateway.stats[i].tx_count; }
    return result;
}
static void forward(uint8_t i,const hexcan_gw_frame_t *f,uint32_t now)
{
    pending_queue_t *q=&gateway.tx[i];
    if (!q->count) {
        uint8_t result=submit(i,f);
        if (result==HEXCAN_GW_QUEUED) { return; }
        if (result!=HEXCAN_GW_BUSY) { ++gateway.stats[i].tx_lost; return; }
    }
    if(q->count>=TX_DEPTH) { ++health.port[i].tx_full; ++gateway.stats[i].tx_lost; return; }
    q->entry[(q->head+q->count)%TX_DEPTH]=(pending_t){.frame=*f,.queued=now}; ++q->count;
    if (q->count > health.port[i].tx_peak) { health.port[i].tx_peak = q->count; }
}
static void drain(uint8_t i,uint32_t now)
{
    pending_queue_t *q=&gateway.tx[i];
    if (!q->count) { return; }
    pending_t *p=&q->entry[q->head];
    bool expired = (uint32_t)(now-p->queued) >= FORWARD_MS;
    if (expired) { ++health.port[i].tx_expired; }
    uint8_t result = expired ? HEXCAN_GW_REFUSED : submit(i, &p->frame);
    if (result==HEXCAN_GW_BUSY) { return; }
    if (result!=HEXCAN_GW_QUEUED) { ++gateway.stats[i].tx_lost; }
    q->head=(q->head+1U)%TX_DEPTH; --q->count;
}
bool addon_gateway_service(uint32_t now)
{
    if (!addon_gateway_active()) { return recheck(now); }
    uint32_t gap = now - last_service;
    last_service = now;
    if (gap > health.max_gap_ms) { health.max_gap_ms = gap; }
    if (addon_io_modes()!=gateway.mask) { first_fault(2); gateway.reported_fault=true; return addon_gateway_stop(); }
    if ((uint32_t)(now-gateway.renewed)>=LEASE_MS) {
        first_fault(3);
        return addon_gateway_stop();
    }
    for (uint8_t i=0;i<PORTS;++i) {
        drain(i,now);
        addon_detect_t *d=&gateway.detector[i];
        hexcan_gw_frame_t f; uint32_t loss=0; bool error=false;
        bool received=addon_io_gateway_receive(i,&f,&loss,&error);
        gateway.stats[i].rx_lost+=loss;
        health.port[i].bus_lost += loss;
        if (error) {
            if (d->locked && !d->data_scan) { first_fault(4); }
            addon_detect_error(d);
        }
        if (received) {
            f.port=(uint8_t)(PORTS*gateway.slot+i);
            if(f.origin==HEXCAN_GW_RAW) { addon_detect_observe(d,f.flags,now); }
            const bool trusted=d->locked && !d->ambiguous && !error && (!d->automatic || !d->tainted) &&
                               (!(f.flags&HEXCAN_GW_BRS) || d->data);
            ++gateway.stats[i].rx_count;
            if (trusted) {
                uint8_t targets = hexcan_gw_destinations(&gateway.config, &f);
                unsigned slot_base = PORTS * gateway.slot;
                for (uint8_t target = 0; target < PORTS; ++target) {
                    if (targets & (1U << (slot_base + target))) { forward(target, &f, now); }
                }
                const uint8_t other_slot = gateway.slot ? 0x07U : 0x38U;
                if ((targets & other_slot) || hexcan_gw_filter_matches(&gateway.filter[i], &f)) {
                    monitor(&f, i, now, (targets & other_slot) != 0);
                } else {
                    ++gateway.filtered[i];
                }
            } else {
                ++gateway.stats[i].rx_lost;
            }
        }
        if (addon_detect_step(d,now)) {
            if ((gateway.mask&(1U<<i)) || !addon_io_retime(i,&d->programmed)) { return addon_gateway_stop(); }
        }
    }
    return true;
}
void addon_gateway_command(void *unused,const hexcan_gw_request_t *r,hexcan_gw_result_t *out)
{
    (void)unused;
    uint32_t now=addon_io_now_ms();
    bool current=gateway.generation && r->slot==gateway.slot && r->generation==gateway.generation;
    if (r->op==HEXCAN_GW_APPLY) { out->status=apply(r,now) ? HEXCAN_GW_OK : HEXCAN_GW_REFUSED; }
    else if (r->op==HEXCAN_GW_STOP && (!gateway.generation || r->slot==gateway.slot) && (!r->generation || current)) {
        out->status=addon_gateway_stop() ? HEXCAN_GW_OK : HEXCAN_GW_FAILED;
    } else if (r->op==HEXCAN_GW_POLL && (!r->generation || current)) {
        out->status=HEXCAN_GW_OK;
        if (current) {
            gateway.renewed=now;
            while(out->count<HEXCAN_GW_BATCH && gateway.rx_count) {
                const pending_t *entry = &gateway.rx[gateway.order[0]];
                bool expired = now - entry->queued >= MONITOR_MAX_MS;
                if (!expired) { out->frames[out->count++] = entry->frame; }
                remove_rx(0, expired ? EXPIRED : DELIVERED);
            }
        }
    } else if (current && r->dest/PORTS==gateway.slot && r->frame.origin==HEXCAN_GW_RAW) {
        uint8_t i=r->dest%PORTS;
        bool manual=r->op==HEXCAN_GW_SEND && r->dest==r->frame.port && !(r->frame.flags&HEXCAN_GW_ESI);
        bool routed=r->op==HEXCAN_GW_TX && r->frame.port/PORTS!=gateway.slot &&
                    (hexcan_gw_destinations(&gateway.config,&r->frame)&(1U<<r->dest));
        if ((manual || routed) && (gateway.mask&(1U<<i)) &&
            hexcan_gw_frame_fits(&gateway.config.port[r->dest],&r->frame)) {
            out->status=gateway.tx[i].count ? HEXCAN_GW_BUSY : submit(i,&r->frame);
            if(out->status==HEXCAN_GW_QUEUED) { gateway.renewed=now; }
            else { ++gateway.stats[i].tx_lost; }
        }
    }
    out->generation=gateway.generation;
    out->filters_active = gateway.generation && gateway.filters_active;
    if (out->filters_active) { memcpy(out->filtered, gateway.filtered, sizeof(out->filtered)); }
    for(uint8_t i=0;i<PORTS;++i) {
        gateway.stats[i].tx_lost+=addon_io_gateway_tx_lost(i);
        out->port[i]=gateway.stats[i];
        if (gateway.generation) { addon_detect_status(&gateway.detector[i],&out->port[i]); }
        else { out->port[i].state=(gateway.fault || gateway.reported_fault) ? HEXCAN_GW_FAULT : HEXCAN_GW_OFFLINE; }
        out->port[i].mode=(addon_io_modes()&(1U<<i)) ? HEXCAN_GW_RW : HEXCAN_GW_RO;
    }
}
