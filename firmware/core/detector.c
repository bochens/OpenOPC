#include "detector.h"
#include <string.h>

/* Per-sample steps of the running quantile and median, times 256. The noise
 * step up : down is 5 : 1, so it settles where 16% of samples lie further
 * below the steady level. For random noise that is one standard deviation. */
#define NOISE_UP 5
#define NOISE_DOWN 1
#define LO_BASE_STEP 4
#define STILL (256 * DET_FIND_GAIN) /* one count: a signal without noise is followed too */
/* The finding filter's top comes late by its length less 1 (7 samples), the
 * height filter's by half of its length less 1 (1.5). */
#define LAG ((2u * DET_FIND_LEN - DET_HEIGHT_GAIN) / 2)
/* From the finding filter's sums, times 256, to the height filter's */
#define HEIGHT_SHIFT (8 + 2 * DET_FIND_BITS - DET_HEIGHT_BITS)
#define WARMUP 32u           /* samples until the filters hold real samples */
#define LEARN_SAMPLES 65536u /* before the level and noise are trusted */
#define LEARN_BOOST 8        /* larger steps in the first half of learning */
#define NOISE_START (200 * 256)

/* Follows the steady level and its slope. Call it with every 8th sample. It keeps
 * up with swings of a few hundred hertz. */
static inline int32_t follow(int32_t e, int32_t noise, int32_t *slope)
{
    int32_t most = 3 * noise + STILL;
    e = e > most ? most : e < -most ? -most : e;
    *slope += e / 256;
    return e / 8 + e / 16;
}

/* Sum of the last samples up to p, for the height */
static inline int32_t sum_height(const uint16_t *p)
{
#if DET_HEIGHT_BITS == 2
    return p[0] + p[-1] + p[-2] + p[-3];
#else
    return p[0] + p[-1];
#endif
}
_Static_assert(DET_HEIGHT_BITS == 1 || DET_HEIGHT_BITS == 2, "sum_height");
_Static_assert(2 * DET_FIND_LEN <= DET_HISTORY && LAG + DET_HEIGHT_GAIN <= DET_HISTORY, "history");

void detector_init(detector_t *d, const detector_cfg_t *cfg)
{
    memset(d, 0, sizeof *d);
    d->cfg = *cfg;
    detector_relearn(d);
}

void detector_relearn(detector_t *d)
{
    d->n = 0;
    d->in_pulse = false;
    d->settling = false;
    d->low_run = 0;
    d->noise_q = NOISE_START;
    d->slope_q = 0;
}

bool detector_ready(const detector_t *d) { return d->n >= LEARN_SAMPLES; }

static void set_threshold(detector_t *d)
{
    int32_t t = (int32_t)(((int64_t)d->noise_q * d->cfg.threshold_sigma_x16) >> 12);
    if (t < d->cfg.threshold_min)
        t = d->cfg.threshold_min;
    d->threshold_on = t;
    d->threshold_off = t / 2;
}

static void finish(detector_t *d, pulse_t *p)
{
    p->start = d->start;
    p->length = (uint16_t)(d->length > 65535 ? 65535 : d->length);
    p->height_hi = d->peak_hi;
    p->height_lo = d->peak_lo;
    p->flags = 0;
    int32_t area = d->area_hi;
    p->height = d->peak_hi;
    if (d->hi_was_full) {
        p->flags |= PULSE_LOW_GAIN;
        p->height = d->peak_lo;
        area = d->area_lo;
        if (d->lo_was_full)
            p->flags |= PULSE_TOO_LARGE;
    }
    if (p->height < 1)
        p->height = 1;
    int64_t w = (int64_t)area * 16 / p->height;
    p->width_x16 = (uint16_t)(w < 0 ? 0 : w > 65535 ? 65535 : w);
    if (p->width_x16 < d->cfg.width_min_x16)
        p->flags |= PULSE_TOO_SHORT;
    /* A full channel has a flat top, so its width means little. */
    if (d->length > d->cfg.length_max ||
        (p->width_x16 > d->cfg.width_max_x16 && !(p->flags & PULSE_TOO_LARGE)))
        p->flags |= PULSE_TOO_LONG;
}

/* Learn the steady level and the noise, without looking for pulses. */
static void learn(detector_t *d, const uint16_t *lo, int i, int32_t find)
{
    if (d->n < WARMUP) {
        d->base_q = find * 256;
        d->lo_base_q = lo[i] * DET_HEIGHT_GAIN * 256;
    } else {
        int boost = d->n < LEARN_SAMPLES / 2 ? LEARN_BOOST : 1;
        int32_t e = find * 256 - d->base_q;
        int32_t height = sum_height(lo + i);
        d->base_q += d->slope_q;
        if (!(d->n & 7))
            d->base_q += follow(e, d->noise_q, &d->slope_q);
        d->noise_q += -e > d->noise_q ? NOISE_UP * boost : -NOISE_DOWN * boost;
        d->lo_base_q += height * 256 > d->lo_base_q ? LO_BASE_STEP * boost
                                                : -LO_BASE_STEP * boost;
    }
    d->n++;
}

/* One sample inside a pulse, or while the level settles after a jump.
 * Returns true when p holds a finished pulse. */
static bool inside(detector_t *d, const uint16_t *hi, const uint16_t *lo, int i,
                   int32_t e, pulse_t *p)
{
    int32_t x = e >> 8;
    d->length++;
    d->busy++;
    if (d->settling) {
        /* The level jumped and stayed. Follow it quickly, and count again
         * once it is quiet. */
        int32_t height = sum_height(lo + i);
        d->base_q += e / 64;
        d->slope_q = 0;
        d->lo_base_q += (height * 256 - d->lo_base_q) / 64;
        d->low_run = 0;
        if (x < d->threshold_off && x > -d->threshold_off)
            d->settling = d->in_pulse = false;
        return false;
    }
    /* Taken LAG samples late, so that the top of a pulse lines up with its
     * top in the finding filter. */
    const uint16_t *h = hi + i - LAG, *l = lo + i - LAG;
    int32_t v = sum_height(h) - (d->base_q >> HEIGHT_SHIFT);
    int32_t w = sum_height(l) - (d->lo_base_q >> 8);
    d->area_hi += v;
    d->area_lo += w;
    if (v > d->peak_hi)
        d->peak_hi = v;
    if (w > d->peak_lo)
        d->peak_lo = w;
    d->hi_was_full |= h[0] >= d->cfg.hi_full;
    d->lo_was_full |= l[0] >= d->cfg.lo_full;
    if (d->length > d->cfg.length_max)
        d->settling = true;
    else if (x >= d->threshold_off)
        return false;
    finish(d, p);
    d->in_pulse = d->settling;
    return true;
}

int detector_run(detector_t *d, const uint16_t *hi, const uint16_t *lo, int n,
                 pulse_t *out, int out_max)
{
    int found = 0;
    /* With filters of 8 samples:
     * sum_a: the last 8 samples. old_a: the 8 before those.
     * find: the last 8 values of sum_a, added up. */
    enum { L = DET_FIND_LEN };
    int32_t sum_a = 0, old_a = 0, find = 0;
    for (int k = 1; k <= L; k++) {
        sum_a += hi[-k];
        old_a += hi[-k - L];
        for (int m = 0; m < L; m++)
            find += hi[-k - m];
    }

    set_threshold(d);
    /* The path without a pulse runs a million times a second, so it keeps its
     * values in local variables. */
    int32_t base = d->base_q, noise = d->noise_q, slope = d->slope_q;
    int32_t on = d->threshold_on;
    for (int i = 0; i < n; i++) {
        sum_a += hi[i] - hi[i - L];
        old_a += hi[i - L] - hi[i - 2 * L];
        find += sum_a - old_a;
        int32_t e = find * 256 - base;

        if (d->n < LEARN_SAMPLES) {
            learn(d, lo, i, find);
            d->busy++; /* no particle can be found meanwhile */
            if (d->n == LEARN_SAMPLES)
                set_threshold(d);
            base = d->base_q;
            noise = d->noise_q;
            slope = d->slope_q;
            on = d->threshold_on;
            continue;
        }
        base += slope;
        noise += -e > noise ? NOISE_UP : -NOISE_DOWN;
        if ((i & 7) == 0) {
            if (!d->in_pulse && e >> 8 <= on)
                base += follow(e, noise, &slope);
            /* the low gain drifts slowly */
            int32_t height = sum_height(lo + i);
            d->lo_base_q += height * 256 > d->lo_base_q ? 8 * LO_BASE_STEP
                                                    : -8 * LO_BASE_STEP;
        }
        if (!d->in_pulse) {
            int32_t x = e >> 8;
            if (x <= on) {
                if (x >= -on)
                    d->low_run = 0;
                else if (++d->low_run > d->cfg.length_max)
                    d->in_pulse = d->settling = true; /* the level dropped */
                continue;
            }
            d->in_pulse = true;
            d->start = d->samples + (uint32_t)i;
            d->length = 0;
            d->peak_hi = d->peak_lo = d->area_hi = d->area_lo = 0;
            d->hi_was_full = d->lo_was_full = false;
        }
        pulse_t p;
        d->base_q = base;
        d->slope_q = slope;
        if (inside(d, hi, lo, i, e, &p)) {
            if (found < out_max)
                out[found++] = p;
            else
                d->lost++;
        }
        base = d->base_q;
        slope = d->slope_q;
    }
    d->base_q = base;
    d->slope_q = slope;
    d->noise_q = noise;
    d->samples += (uint32_t)n;
    return found;
}

float detector_hi_level(const detector_t *d) { return (float)d->base_q / (256.0f * DET_FIND_GAIN); }
float detector_lo_level(const detector_t *d) { return (float)d->lo_base_q / (256.0f * DET_HEIGHT_GAIN); }
float detector_noise(const detector_t *d) { return (float)d->noise_q / (256.0f * DET_FIND_GAIN); }
