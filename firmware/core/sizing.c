#include "sizing.h"
#include <math.h>
#include <string.h>

/* Share of the height of an 18 us pulse that the 4-sample sum keeps. */
#ifndef HEIGHT_KEPT
#define HEIGHT_KEPT 0.97f
#endif

/* Straight lines between table points on log-log axes. */
float sizing_response_na(particles_t kind, float um)
{
    const float *d = response_um, *na = response_tables[kind].na;
    int i = 1;
    while (i < RESPONSE_POINTS - 1 && um > d[i])
        i++;
    float f = logf(um / d[i - 1]) / logf(d[i] / d[i - 1]);
    return na[i - 1] * powf(na[i] / na[i - 1], f);
}

float sizing_um(const sizing_t *s, float na)
{
    const float *d = response_um, *t = s->table->na;
    int last = RESPONSE_POINTS - 1;
    na /= s->scale;
    if (na <= t[0])
        return d[0];
    if (na >= t[last])
        return d[last];
    int lo = 0, hi = last;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (na >= t[mid])
            lo = mid;
        else
            hi = mid;
    }
    float f = logf(na / t[lo]) / logf(t[hi] / t[lo]);
    return d[lo] * powf(d[hi] / d[lo], f);
}

void sizing_init(sizing_t *s, particles_t kind, float scale, float gain_ratio)
{
    s->table = &response_tables[kind];
    s->scale = scale;
    s->gain_ratio = gain_ratio;
    for (int i = 0; i <= BINS; i++)
        s->edge_na[i] = scale * sizing_response_na(kind, bin_edges_um[i]);
}

float sizing_na(const sizing_t *s, const pulse_t *p)
{
    float counts = (float)p->height / (DET_HEIGHT_GAIN * HEIGHT_KEPT);
    return (p->flags & PULSE_LOW_GAIN) ? counts * LO_NA_PER_COUNT
                                       : counts * LO_NA_PER_COUNT / s->gain_ratio;
}

int sizing_bin(const sizing_t *s, float na)
{
    int b = -1;
    while (b < BINS && na >= s->edge_na[b + 1])
        b++;
    return b;
}

void counts_clear(counts_t *c) { memset(c, 0, sizeof *c); }

void counts_add(counts_t *c, const sizing_t *s, const pulse_t *p)
{
    if (p->flags & PULSE_TOO_LONG) {
        c->too_long++;
        return;
    }
    if (p->flags & PULSE_TOO_SHORT) {
        c->spikes++;
        return;
    }
    int b = sizing_bin(s, sizing_na(s, p));
    if (b >= BINS || (p->flags & PULSE_TOO_LARGE)) {
        c->above++;
        return;
    }
    if (b < 0) {
        c->below++;
        return;
    }
    c->bin[b]++;
    c->width_sum += p->width_x16 / 16.0 * 1e6 / DET_SAMPLE_HZ;
    c->width_n++;
    /* Both channels read well in this range, so their ratio is the gain. */
    if (!(p->flags & PULSE_LOW_GAIN) && p->height_lo > 60 * DET_HEIGHT_GAIN) {
        c->hi_sum += p->height_hi;
        c->lo_sum += p->height_lo;
        c->ratio_n++;
    }
}

float concentration(uint32_t n, float volume_cm3, float live)
{
    if (volume_cm3 <= 0 || live <= 0)
        return NAN;
    return (float)n / (volume_cm3 * live);
}
