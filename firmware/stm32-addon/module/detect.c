#include "detect.h"
#include <string.h>

enum { WINDOW_MS=180, STALE_MS=2500, EVIDENCE=3 };
static const uint32_t hs_rates[]={500000,250000,125000,1000000};
static const uint32_t ft_rates[]={125000,100000,50000};
static const uint32_t data_rates[]={2000000,1000000,4000000};

static uint8_t nominal_count(const addon_detect_t *d)
{ return (d->request.nominal_bps || d->data_scan) ? 1U : (d->channel==2 ? 3U : 4U); }
static uint8_t data_count(const addon_detect_t *d)
{
    return d->channel!=2 && !d->request.data_bps &&
           (d->request.format==HEXCAN_GW_FORMAT_AUTO || d->request.format==HEXCAN_GW_FORMAT_BRS) ? 3U : 1U;
}
static uint32_t nominal_rate(const addon_detect_t *d,uint8_t i)
{
    if (d->request.nominal_bps) { return d->request.nominal_bps; }
    if (d->data_scan) { return d->nominal; }
    return d->channel==2 ? ft_rates[i] : hs_rates[i];
}
static void candidate(addon_detect_t *d)
{
    const uint8_t n=data_count(d);
    uint8_t format=d->request.format;
    if (format==HEXCAN_GW_FORMAT_AUTO) { format=d->channel==2 ? HEXCAN_GW_FORMAT_CLASSIC : HEXCAN_GW_FORMAT_BRS; }
    d->programmed=(addon_timing_t){.nominal=nominal_rate(d,d->index/n),.format=format};
    if (format==HEXCAN_GW_FORMAT_BRS) {
        d->programmed.data=d->request.data_bps ? d->request.data_bps : data_rates[d->index%n];
    }
    d->count=nominal_count(d)*n;
}
void addon_detect_start(addon_detect_t *d,uint8_t ch,const hexcan_gw_port_t *req,uint32_t now)
{
    *d=(addon_detect_t){.request=*req,.channel=ch,.since=now,.last_rx=now,.last_brs=now};
    d->automatic=!req->nominal_bps || req->format==HEXCAN_GW_FORMAT_AUTO ||
                 (req->format==HEXCAN_GW_FORMAT_BRS && !req->data_bps);
    d->locked=!d->automatic;
    d->nominal=d->locked ? req->nominal_bps : 0;
    d->data=d->locked ? req->data_bps : 0;
    candidate(d);
}
static uint8_t increment(uint8_t n) { return n<EVIDENCE ? n+1U : n; }
void addon_detect_observe(addon_detect_t *d,uint8_t flags,uint32_t now)
{
    d->last_rx=now;
    const uint8_t seen=(flags&HEXCAN_GW_FD) ? HEXCAN_GW_SEEN_FD : HEXCAN_GW_SEEN_CLASSIC;
    d->observed|=seen;
    d->good=increment(d->good);
    if (flags&HEXCAN_GW_BRS) { d->last_brs=now; d->brs_good=increment(d->brs_good); d->observed|=HEXCAN_GW_SEEN_BRS; }
}
void addon_detect_error(addon_detect_t *d) { d->tainted=true; }
static int unique(uint8_t mask)
{
    if (!mask || (mask&(mask-1U))) { return -1; }
    for(int i=0;i<4;++i) { if(mask==(1U<<i)) {return i;} }
    return -1;
}
bool addon_detect_step(addon_detect_t *d,uint32_t now)
{
    if (!d->automatic) { return false; }
    if (!d->locked && (uint32_t)(now-d->last_rx)>=STALE_MS) { d->ambiguous=false; }
    if (d->locked && ((uint32_t)(now-d->last_rx)>=STALE_MS ||
        (d->data && (uint32_t)(now-d->last_brs)>=STALE_MS) || (!d->data_scan && d->tainted))) {
        hexcan_gw_port_t cfg=d->request;
        addon_detect_start(d,d->channel,&cfg,now);
        return true;
    }
    uint32_t dwell=d->good && d->good<EVIDENCE && !d->tainted ? 3200U : WINDOW_MS;
    if ((d->locked && !d->data_scan) || (uint32_t)(now-d->since)<dwell) { return false; }
    uint8_t n=data_count(d), row=d->index/n, col=d->index%n;
    if (!d->tainted && d->good>=EVIDENCE) {
        d->nominal_evidence|=(uint8_t)(1U<<row);
        d->seen[row]|=d->observed;
        if (d->brs_good>=EVIDENCE) { d->brs_evidence[row]|=(uint8_t)(1U<<col); }
    }
    if (++d->index>=d->count) {
        int nr=unique(d->nominal_evidence);
        if (nr<0 && d->nominal_evidence) { d->ambiguous=true; }
        if (nr>=0 && (uint32_t)(now-d->last_rx)<STALE_MS) {
            const uint32_t found=nominal_rate(d,(uint8_t)nr);
            int dr=unique(d->brs_evidence[nr]);
            uint8_t evidence=d->seen[nr];
            if (dr>=0 || !d->data_scan) { d->ambiguous=false; }
            if (d->brs_evidence[nr] && dr<0) { d->ambiguous=true; }
            d->nominal=found; d->locked=true;
            if(dr>=0 && (uint32_t)(now-d->last_brs)<STALE_MS) { d->data=d->request.data_bps ? d->request.data_bps : data_rates[dr]; }
            d->data_scan=d->channel!=2 && !d->data &&
                (d->request.format==HEXCAN_GW_FORMAT_BRS || d->request.format==HEXCAN_GW_FORMAT_AUTO);
            if (!d->data_scan) {
                d->programmed=(addon_timing_t){.nominal=found,.data=d->data,
                    .format=d->data ? HEXCAN_GW_FORMAT_BRS : d->request.format};
                if (d->programmed.format==HEXCAN_GW_FORMAT_AUTO) { d->programmed.format=HEXCAN_GW_FORMAT_CLASSIC; }
                d->observed=evidence; d->tainted=false;
                return true;
            }
        }
        d->index=0; d->nominal_evidence=0;
        memset(d->brs_evidence,0,sizeof(d->brs_evidence)); memset(d->seen,0,sizeof(d->seen));
    }
    d->since=now; d->good=d->brs_good=0; d->tainted=false;
    if (!d->locked) { d->observed=0; }
    candidate(d);
    return true;
}
bool addon_detect_armable(const addon_detect_t *d) { return d->locked && !d->data_scan && !d->ambiguous; }
void addon_detect_status(const addon_detect_t *d,hexcan_gw_status_t *p)
{
    p->nominal_bps=d->nominal; p->data_bps=d->data;
    p->state=d->ambiguous ? HEXCAN_GW_AMBIGUOUS : (d->locked ? HEXCAN_GW_LOCKED : HEXCAN_GW_SCANNING);
    p->format=d->request.format;
    if (p->format==HEXCAN_GW_FORMAT_AUTO && d->locked) {
        p->format=d->data ? HEXCAN_GW_FORMAT_BRS :
                  (d->observed&HEXCAN_GW_SEEN_FD ? HEXCAN_GW_FORMAT_FD : HEXCAN_GW_FORMAT_CLASSIC);
    }
    p->observed=d->observed;
}
