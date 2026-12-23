/* Lets end_to_end.py feed samples to the real firmware's pulse finder and sizing code. */
#include "capture.h"
#include "config.h"
#include "sizing.h"
#include <string.h>

static detector_t d;
static capture_t cap;
static sizing_t z;
static counts_t c;

static int table = -1;                  /* -1: the firmware's default */
void shim_table(int kind) { table = kind; }

void shim_start(float size_scale)
{
    config_t cfg;
    config_defaults(&cfg);
    sizing_init(&z, table < 0 ? (particles_t)cfg.particles : (particles_t)table, size_scale > 0 ? size_scale : cfg.size_scale, cfg.gain_ratio);
    /* as in core/instrument.c, apply_config() */
    detector_cfg_t dc = {
        .threshold_sigma_x16 = (uint16_t)(cfg.threshold_sigma * 16),
        .threshold_min = (int32_t)(cfg.threshold_min_na * cfg.gain_ratio / LO_NA_PER_COUNT * DET_FIND_GAIN * 0.81f),
        .hi_full = 3900, .lo_full = 3950,
        .width_min_x16 = 6 * 16, .width_max_x16 = 40 * 16, .length_max = 400,
    };
    detector_init(&d, &dc);
    capture_init(&cap);
    counts_clear(&c);
}

/* n is a multiple of CAPTURE_BLOCK. Returns the number of pulses, their current and size. */
int shim_run(const uint16_t *hi, const uint16_t *lo, int n, float *na, float *um, uint64_t *start, int max)
{
    int k = 0;
    for (int i = 0; i + CAPTURE_BLOCK <= n; i += CAPTURE_BLOCK) {
        const uint16_t *h, *l;
        pulse_t p[64];
        capture_block(&cap, hi + i, lo + i, &h, &l);
        int m = detector_run(&d, h, l, CAPTURE_BLOCK, p, 64);
        for (int j = 0; j < m; j++) {
            counts_add(&c, &z, &p[j]);
            if (k < max && !(p[j].flags & (PULSE_TOO_LONG | PULSE_TOO_SHORT))) {
                na[k] = sizing_na(&z, &p[j]);
                um[k] = sizing_um(&z, na[k]);
                start[k++] = p[j].start;
            }
        }
    }
    return k;
}

void shim_clear(void) { counts_clear(&c); d.samples = d.busy = 0; }

/* bins, then below, above, spikes, too long, live share, noise nA, threshold nA */
void shim_result(double *out)
{
    for (int i = 0; i < BINS; i++)
        out[i] = c.bin[i];
    out[BINS] = c.below;
    out[BINS + 1] = c.above;
    out[BINS + 2] = c.spikes;
    out[BINS + 3] = c.too_long;
    out[BINS + 4] = 1 - (double)d.busy / (double)(d.samples ? d.samples : 1);
    out[BINS + 5] = detector_noise(&d) * HI_NA_PER_COUNT;
    out[BINS + 6] = d.threshold_on / 1.0 / DET_FIND_GAIN * HI_NA_PER_COUNT / 0.81;
}
float shim_edge(int i) { return bin_edges_um[i]; }
