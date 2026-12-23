/* Lets counting_test.py run the firmware's own pulse finder (firmware/core/detector.c). */
#include "detector.h"

int find_pulses(const uint16_t *hi, const uint16_t *lo, int n, float sigma, float *height, float *start, int *flags,
                int max, double *busy)
{
    detector_cfg_t cfg = {.threshold_sigma_x16 = (uint16_t)(sigma * 16), .hi_full = 3900, .lo_full = 3950,
                          .width_min_x16 = 6 * 16, .width_max_x16 = 40 * 16, .length_max = 400};
    static detector_t d;
    pulse_t p[64];
    int count = 0;
    detector_init(&d, &cfg);
    for (int i = 64; i + 512 <= n; i += 512) {          /* blocks of 512 samples, as in the board's memory */
        int k = detector_run(&d, hi + i, lo + i, 512, p, 64);
        for (int j = 0; j < k && count < max; j++, count++) {
            height[count] = (float)p[j].height / DET_HEIGHT_GAIN;
            start[count] = (float)p[j].start;
            flags[count] = p[j].flags;
        }
    }
    *busy = (double)(d.busy - 65536) / (double)(d.samples - 65536);
    return count;
}
