#include "detector.h"
#include <string.h>

/* Per-sample steps of the running median and quantile, times 256. The noise
 * step up : down is 21 : 4, so it settles where 16% of samples lie further
 * below the steady level. For random noise that is one standard deviation. */
#define BASE_STEP 32
#define NOISE_UP 21
#define NOISE_DOWN 4
#define LO_BASE_STEP 4
#define LAG 6u               /* finding filter delay 7, height filter 1.5 */
#define WARMUP 32u           /* samples until the filters hold real samples */
#define LEARN_SAMPLES 65536u /* before the level and noise are trusted */
#define LEARN_BOOST 8        /* larger steps in the first half of learning */
#define NOISE_START (200 * 256)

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
        int32_t l4 = lo[i] + lo[i - 1] + lo[i - 2] + lo[i - 3];
        d->base_q += e > 0 ? BASE_STEP * boost : -BASE_STEP * boost;
        d->noise_q += -e > d->noise_q ? NOISE_UP * boost : -NOISE_DOWN * boost;
        d->lo_base_q += l4 * 256 > d->lo_base_q ? LO_BASE_STEP * boost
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
        int32_t l4 = lo[i] + lo[i - 1] + lo[i - 2] + lo[i - 3];
        d->base_q += e / 64;
        d->lo_base_q += (l4 * 256 - d->lo_base_q) / 64;
        d->low_run = 0;
        if (x < d->threshold_off && x > -d->threshold_off)
            d->settling = d->in_pulse = false;
        return false;
    }
    /* Taken LAG samples late, so that the top of a pulse lines up with its
     * top in the finding filter. */
    const uint16_t *h = hi + i - LAG, *l = lo + i - LAG;
    int32_t v = h[0] + h[-1] + h[-2] + h[-3] - (d->base_q >> 12); /* 256 x 64 / 4 */
    int32_t w = l[0] + l[-1] + l[-2] + l[-3] - (d->lo_base_q >> 8);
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
    /* sum_a: the last 8 samples. old_a: the 8 before those.
     * find: the last 8 values of sum_a, added up. */
    int32_t sum_a = 0, old_a = 0, find = 0;
    for (int k = 1; k <= 8; k++) {
        sum_a += hi[-k];
        old_a += hi[-k - 8];
        for (int m = 0; m < 8; m++)
            find += hi[-k - m];
    }

    set_threshold(d);
    /* The path without a pulse runs a million times a second, so it keeps its
     * values in local variables. */
    int32_t base = d->base_q, noise = d->noise_q;
    int32_t on = d->threshold_on;
    for (int i = 0; i < n; i++) {
        sum_a += hi[i] - hi[i - 8];
        old_a += hi[i - 8] - hi[i - 16];
        find += sum_a - old_a;
        int32_t e = find * 256 - base;

        if (d->n < LEARN_SAMPLES) {
            learn(d, lo, i, find);
            d->busy++; /* no particle can be found meanwhile */
            if (d->n == LEARN_SAMPLES)
                set_threshold(d);
            base = d->base_q;
            noise = d->noise_q;
            on = d->threshold_on;
            continue;
        }
        base += e > 0 ? BASE_STEP : -BASE_STEP;
        noise += -e > noise ? NOISE_UP : -NOISE_DOWN;
        if ((i & 7) == 0) { /* the low gain drifts slowly: look less often */
            int32_t l4 = lo[i] + lo[i - 1] + lo[i - 2] + lo[i - 3];
            d->lo_base_q += l4 * 256 > d->lo_base_q ? 8 * LO_BASE_STEP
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
        if (inside(d, hi, lo, i, e, &p)) {
            if (found < out_max)
                out[found++] = p;
            else
                d->lost++;
        }
        base = d->base_q;
    }
    d->base_q = base;
    d->noise_q = noise;
    d->samples += (uint32_t)n;
    return found;
}

float detector_hi_level(const detector_t *d) { return (float)d->base_q / (256.0f * DET_FIND_GAIN); }
float detector_lo_level(const detector_t *d) { return (float)d->lo_base_q / (256.0f * DET_HEIGHT_GAIN); }
float detector_noise(const detector_t *d) { return (float)d->noise_q / (256.0f * DET_FIND_GAIN); }
