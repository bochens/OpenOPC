/* Lets chain_test.py feed samples to the firmware's pulse finder and sizing. */
#include "detector.h"
#include "sizing.h"

/* Returns the number of pulses. noise: the noise found, nA. */
int chain_run(const uint16_t *hi, const uint16_t *lo, int n, int kind, float *na, float *um,
              float *width, int *flags, float *start, int max, float *noise)
{
    /* as in core/instrument.c, apply_config() */
    detector_cfg_t cfg = {
        .threshold_sigma_x16 = 6 * 16,
        .threshold_min = (int32_t)(0.05f * HIGH_GAIN / LO_NA_PER_COUNT * DET_FIND_GAIN * 0.83f),
        .hi_full = 3900, .lo_full = 3950,
        .width_min_x16 = 6 * 16, .width_max_x16 = 40 * 16, .length_max = 400,
    };
    static detector_t d;
    static sizing_t z;
    pulse_t p[64];
    int count = 0;
    detector_init(&d, &cfg);
    sizing_init(&z, (particles_t)kind, 1, HIGH_GAIN);
    for (int i = CAPTURE_BLOCK; i + CAPTURE_BLOCK <= n; i += CAPTURE_BLOCK) {
        int k = detector_run(&d, hi + i, lo + i, CAPTURE_BLOCK, p, 64);
        for (int j = 0; j < k && count < max; j++, count++) {
            na[count] = sizing_na(&z, &p[j]);
            um[count] = sizing_um(&z, na[count]);
            width[count] = p[j].width_x16 / 16.0f;
            flags[count] = p[j].flags;
            start[count] = (float)p[j].start;
        }
    }
    *noise = detector_noise(&d) * LO_NA_PER_COUNT / HIGH_GAIN;
    return count;
}
