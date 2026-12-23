/* Lets chain_test.py feed samples to the firmware's pulse finder and sizing. */
#include "capture.h"
#include "detector.h"
#include "merge.h"
#include "sizing.h"
#include <stdlib.h>

/* Returns the number of pulses. noise: the noise found, nA. live: share of the time outside pulses. */
int chain_run(const uint16_t *hi, const uint16_t *lo, const uint16_t *big, int n, int kind,
              float *na, float *um, float *width, int *flags, float *start, int max, float *noise,
              float *live)
{
    /* as in core/instrument.c, apply_config() */
    detector_cfg_t cfg = {
        .threshold_sigma_x16 = (uint16_t)(5.8f * 16),
        .threshold_min = (int32_t)(0.1f * HIGH_GAIN / LO_NA_PER_COUNT * DET_FIND_GAIN * 0.84f),
        .hi_full = 2390, .lo_full = MERGE_FULL - 100,
        .width_min_x16 = 56, .width_max_x16 = 48 * 16, .length_max = 400,
    };
    static detector_t d;
    static merge_t m;
    static sizing_t z;
    /* the finder looks back a few samples, into the block before */
    uint16_t *low = calloc((size_t)n, sizeof *low);
    pulse_t p[64];
    int count = 0;
    detector_init(&d, &cfg);
    merge_init(&m);
    sizing_init(&z, (particles_t)kind, 1, HIGH_GAIN);
    for (int i = CAPTURE_BLOCK; i + CAPTURE_BLOCK <= n; i += CAPTURE_BLOCK) {
        merge_run(&m, lo + i, big + i, low + i, CAPTURE_BLOCK, d.n ? (int)detector_lo_level(&d) : MERGE_DARK);
        int k = detector_run(&d, hi + i, low + i, CAPTURE_BLOCK, p, 64);
        for (int j = 0; j < k && count < max; j++, count++) {
            na[count] = sizing_na(&z, &p[j]);
            um[count] = sizing_um(&z, na[count]);
            width[count] = p[j].width_x16 / 16.0f;
            flags[count] = p[j].flags;
            start[count] = (float)p[j].start;
        }
    }
    free(low);
    *noise = detector_noise(&d) * LO_NA_PER_COUNT / HIGH_GAIN;
    *live = 1 - (float)d.busy / (float)d.samples;
    return count;
}
