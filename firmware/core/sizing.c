#include "sizing.h"
#include <math.h>
#include <string.h>

/* Share of the height of an 18 us pulse that the 4-sample sum keeps. */
#define HEIGHT_KEPT 0.97f

/* Straight lines between table points on log-log axes. */
float sizing_response_na(float um)
{
    const response_point_t *t = response_table;
    int i = 1;
    while (i < response_points - 1 && um > t[i].um)
        i++;
    float f = logf(um / t[i - 1].um) / logf(t[i].um / t[i - 1].um);
    return t[i - 1].na * powf(t[i].na / t[i - 1].na, f);
}

float sizing_um(const sizing_t *s, float na)
{
    const response_point_t *t = response_table;
    int last = response_points - 1;
    na /= s->scale;
    if (na <= t[0].na)
        return t[0].um;
    if (na >= t[last].na)
        return t[last].um;
    int lo = 0, hi = last;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (na >= t[mid].na)
            lo = mid;
        else
            hi = mid;
    }
    float f = logf(na / t[lo].na) / logf(t[hi].na / t[lo].na);
    return t[lo].um * powf(t[hi].um / t[lo].um, f);
}

void sizing_init(sizing_t *s, float scale, float gain_ratio)
{
    s->scale = scale;
    s->gain_ratio = gain_ratio;
    for (int i = 0; i <= BINS; i++)
        s->edge_na[i] = scale * sizing_response_na(bin_edges_um[i]);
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
