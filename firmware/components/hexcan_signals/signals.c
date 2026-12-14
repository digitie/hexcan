#include "hexcan_signals.h"
#include <math.h>
#include <float.h>

bool hexcan_signal_update(const hexcan_signal_t *d, hexcan_reading_t *r,
                          const hexcan_gw_frame_t *f, int64_t ms)
{
    if (!d || !r || !f || ms < 0 || f->id != d->id || f->port != d->port ||
        !!(f->flags & HEXCAN_GW_IDE) != d->extended || f->origin != HEXCAN_GW_RAW ||
        (f->flags & HEXCAN_GW_RTR) || ms < r->received_ms) { return false; }
    if (d->mux_width && d->mux_width<=16 && hexcan_gw_frame_valid(f) && f->len==d->length &&
        d->mux_bit+d->mux_width<=8*f->len) {
        unsigned selector=0;
        for (unsigned i=0;i<d->mux_width;++i) {
            unsigned b=d->mux_bit+i;
            selector|=((f->data[b/8]>>(b%8))&1U)<<i;
        }
        if (selector!=d->mux_value) { return false; }
    }
    *r = (hexcan_reading_t){.received_ms=ms, .quality=SIGNAL_INVALID};
    if (!hexcan_gw_frame_valid(f) || f->len != d->length || !d->width || d->width > 32) { return true; }
    if (d->mux_width>16 || (d->mux_width && d->mux_bit+d->mux_width>8*f->len) ||
        d->choice_count>32 || (d->choice_count && !d->choices)) { return true; }
    unsigned bit = d->bit;
    uint32_t raw = 0;
    for (unsigned i = 0; i < d->width; ++i) {
        if (bit >= 8U * f->len) { return true; }
        uint32_t v = (f->data[bit / 8] >> (bit % 8)) & 1U;
        if (d->little) { raw |= v << i; ++bit; }
        else { raw = (raw << 1) | v; bit = bit % 8 ? bit - 1 : bit + 15; }
    }
    int64_t value = raw;
    if (d->negative && (raw & (1U << (d->width - 1)))) { value -= INT64_C(1) << d->width; }
    double physical = value * d->scale + d->offset;
    /* Allow rounding at inclusive decimal endpoints such as 3 * 0.1. */
    double epsilon = 4 * DBL_EPSILON * (fabs(value * d->scale) + fabs(d->offset));
    if (isfinite(physical) && isfinite(epsilon) && d->min <= d->max &&
        physical >= d->min - epsilon && physical <= d->max + epsilon) {
        r->value = physical < d->min ? d->min : physical > d->max ? d->max : physical;
        for (unsigned i=0;i<d->choice_count;++i) {
            if (d->choices[i].raw==value) { r->label=d->choices[i].label; break; }
        }
        r->quality = SIGNAL_OK;
    }
    return true;
}

hexcan_quality_t hexcan_signal_quality(const hexcan_signal_t *d, const hexcan_reading_t *r, int64_t now)
{
    if (!d || !r || r->received_ms < 0 || now < r->received_ms) { return SIGNAL_INVALID; }
    if (r->quality != SIGNAL_WAIT && now - r->received_ms >= d->timeout_ms) { return SIGNAL_STALE; }
    return r->quality;
}
