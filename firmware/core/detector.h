/* Finds particle pulses in the two detector channels.
 *
 * Input: 12-bit samples of the high-gain and low-gain channels, 1 per us.
 *
 * Finding a pulse uses the high-gain channel after two running sums of 8
 * samples. Together they have nearly the shape of a pulse, which is the best
 * filter for picking a pulse out of noise. Measuring its height uses a short
 * running sum of 4 samples, which hardly changes the height.
 *
 * The steady level is never quite steady: shaking and room lamps move the stray
 * light. So the level is followed together with its slope. Far-off samples count
 * as slightly off, and during a pulse the level goes on with its last slope. The
 * noise is a running quantile on the side where pulses never go. So neither is
 * pulled up by particles.
 */
#ifndef OPC_DETECTOR_H
#define OPC_DETECTOR_H
#include <stdbool.h>
#include <stdint.h>

#define DET_SAMPLE_HZ 1000000u
#define DET_HISTORY 16
/* Lengths of the two filters, as powers of two. Shorter pulses need shorter
 * filters: another instrument's design.h can set its own. */
#ifndef DET_FIND_BITS
#define DET_FIND_BITS 3    /* two running sums of 8 samples */
#define DET_HEIGHT_BITS 2  /* one of 4 samples */
#endif
#define DET_FIND_LEN (1 << DET_FIND_BITS)
#define DET_FIND_GAIN (1 << 2 * DET_FIND_BITS)
#define DET_HEIGHT_GAIN (1 << DET_HEIGHT_BITS)

enum {
    PULSE_LOW_GAIN = 1,    /* high gain was full, height is from low gain */
    PULSE_TOO_LARGE = 2,   /* low gain was full too: height is a lower limit */
    PULSE_TOO_SHORT = 4,   /* shorter than a particle can be: electrical spike */
    PULSE_TOO_LONG = 8,    /* longer than a particle can be */
};

typedef struct {
    uint16_t threshold_sigma_x16; /* threshold in noise widths, times 16 */
    int32_t threshold_min;        /* lowest threshold, finding-filter units */
    uint16_t hi_full, lo_full;    /* raw counts at which a channel is full */
    uint16_t width_min_x16;       /* area / height, in samples, times 16 */
    uint16_t width_max_x16;
    uint16_t length_max;          /* samples */
} detector_cfg_t;

typedef struct {
    uint64_t start;       /* sample number at which the threshold was crossed */
    uint16_t length;      /* samples above the end threshold */
    uint16_t width_x16;   /* area / height, samples times 16 */
    int32_t height;       /* raw counts x DET_HEIGHT_GAIN, steady level removed,
                             from the channel that flags say */
    int32_t height_hi, height_lo;
    uint8_t flags;
} pulse_t;

typedef struct {
    detector_cfg_t cfg;
    uint32_t n;           /* samples learned from */
    /* steady level and noise, both times 256 */
    int32_t base_q, noise_q, lo_base_q;
    int32_t slope_q;      /* of the steady level, per sample */
    int32_t threshold_on, threshold_off;
    /* pulse in progress */
    bool in_pulse, settling;
    uint64_t start;
    uint32_t length, low_run;
    int32_t peak_hi, peak_lo, area_hi, area_lo;
    bool hi_was_full, lo_was_full;
    /* totals since detector_init. busy: samples in which no new pulse could
     * be found, because of another one or because of learning. */
    uint64_t samples, busy;
    uint32_t lost;        /* pulses that did not fit in the caller's list */
} detector_t;

void detector_init(detector_t *d, const detector_cfg_t *cfg);
/* Forget the steady level and noise and learn them again. */
void detector_relearn(detector_t *d);
/* True once enough samples have passed to trust the level and noise. */
bool detector_ready(const detector_t *d);
/* Process n samples. hi and lo must also hold the DET_HISTORY samples before
 * them, at negative indices (capture_block provides that).
 * Finished pulses go to out, at most out_max.
 * Returns how many were written. */
int detector_run(detector_t *d, const uint16_t *hi, const uint16_t *lo, int n,
                 pulse_t *out, int out_max);

/* Steady level in raw counts, and noise of the finding filter in raw counts. */
float detector_hi_level(const detector_t *d);
float detector_lo_level(const detector_t *d);
float detector_noise(const detector_t *d);
#endif
