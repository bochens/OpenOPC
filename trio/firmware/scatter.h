/* OpenOPC Trio: find the scatter signals of single particles and work out which three belong together.
 *
 * Every particle crosses a green, a red and a violet sheet of light, in this order. In each it scatters light for a moment,
 * and the sensors turn that into a short signal. Five plain sensors see all three signals; the sixth sees only violet, and it sees the smallest particles. All six are sampled together.
 *
 * The work is split in two. finder_search looks at every violet sample and must keep up with the converters, so it runs
 * in an interrupt. finder_look measures the signals it found, which takes longer but happens only when a particle
 * passes. It runs in the main loop, or on a second core.
 *
 * Plain C, no hardware calls, no memory allocation.
 */
#ifndef TRIO_SCATTER_H
#define TRIO_SCATTER_H

#include <stdbool.h>
#include <stdint.h>

enum { RING, SIDE45, SIDE90, SIDE135, TILTED, VIOLET, SENSORS };
enum { GREEN, RED, BLUE, COLOURS };                  /* BLUE is the 405 nm signal */

enum { HISTORY = 16384,                              /* samples kept of each sensor, a power of two: 5.5 ms */
       STEP = 32,                                    /* finder_search works through this many samples at a time */
       TAPS = 7, SPAN = 29, WIDTHS = 11, PHASES = 16, /* stored signal shapes */
       EVEN = 5, TIMERS = 4,
       WAITING = 32,                                 /* stretches that can wait for finder_look, a power of two */
       MAX_PEAKS = 24, MAX_GROUP = 384, MAX_SIGNALS = 16, MAX_MATERIALS = 32 };

typedef enum {
    SMALL,      /* violet signal only: optical size, no flight time */
    FULL,       /* three signals that fit one particle: optical and flight-time size */
    UNCLEAR,    /* more than one way to pair the signals: optical size only */
    DAMAGED     /* bright violet signal without a fitting green and red one */
} particle_kind;

typedef struct {
    particle_kind kind;
    bool clipped;                                    /* at least one sensor hit its limit */
    bool rough;                                      /* too many particles at once: sizes come from the violet signal alone */
    uint64_t time;                                   /* violet crossing, in 1/256 of a sample since the start */
    float flight[2];                                 /* green to red and red to violet, samples; 0 if unknown */
    float height[COLOURS][SENSORS];                  /* converter steps / gain; 0 if not measured, negative if it hit the limit */
    float um;                                        /* best size: brightness and, above 0.6 um, flight time */
    float optical_um;                                /* size from brightness alone */
    float flight_um;                                 /* size of a water drop with this flight time; 0 if unknown or below 0.45 um */
    float misfit;                                    /* how badly the best round, even particle fits its brightness; -1 if not tested */
} particle;

/* Numbers of one instrument. tables.c holds the calculated ones; calibration replaces them. */
typedef struct {
    float find[TAPS];                                /* filter that finds a violet signal */
    float unlike[TAPS][TAPS + 1];                    /* undoes the likeness of the noise in neighbouring samples; the last column is 0 */
    float even[EVEN];                                /* makes the ring exactly as fast as the 45 degree sensor; from calibration */
    struct {
        float shape[WIDTHS][PHASES][SPAN];           /* signal of height 1 as the converter sees it */
        float project[WIDTHS][TAPS][PHASES];         /* best estimate of its height: sum of project x samples */
        float weight[WIDTHS][PHASES];                /* 1 / (error of that height)^2, for noise of 1 step */
    } pulse[3];                                      /* ring and 45; violet; the other three, which are slower */
    float mix[TIMERS][SENSORS];                      /* timing: ring + 45. Ring at its limit: 45. Both at it: the rest. One of those too: 135 */
    int usual[3];                                    /* width of a dim signal, for each of these */
    int limit;                                       /* converter steps at which a sensor counts as at its limit */
    int sizes; const float *um, *first, *second;     /* flight times (samples) against flight-time size */
    const float (*bright)[2];                        /* log of green and red brightness on the mixed angle sensors */
    int steps; const float *small_um, *small_log;    /* log violet height against optical size, rising */
    int fit_sizes, materials, signals;               /* table for the brightness fit */
    const float *fit_log_um;                         /* [fit_sizes] */
    const uint8_t (*fit_signal)[2];                  /* colour and sensor of each signal */
    const int16_t *fit;                              /* log height x 1000 + 3000, [fit_sizes][materials][MAX_SIGNALS] */
    const int16_t (*fit_range)[2][MAX_SIGNALS];      /* smallest and largest of all materials, [fit_sizes] */
} instrument;

extern const instrument trio_design;

typedef struct {                                     /* polystyrene test spheres, density 1.05, one row for each size */
    int sizes; const float *um, *first, *second;     /* flight times, samples */
    const float (*log_height)[COLOURS][SENSORS];     /* 0: no signal there */
    const float (*slope)[COLOURS];                   /* brightness grows with this power of the size */
} spheres;
extern const spheres trio_spheres;

typedef struct {                                     /* samples in which finder_search saw something */
    uint64_t from, count_from, count_to;             /* violet signals outside the last two belong to another stretch */
    int n;
    float base[SENSORS], slope[SENSORS];             /* steady light at the first sample, and its change per sample */
    float noise[SENSORS], mixed_noise[TIMERS], found_noise;
} stretch;

typedef void (*particle_found)(const particle *p, void *user);

typedef struct {
    const instrument *ins;
    const int16_t (*past)[HISTORY];                  /* [SENSORS]; sample n is at n % HISTORY. The converter fills this */
    particle_found tell; void *user;
    float speed;                                     /* air speed / design speed, from the pressure sensor */
    float gap[2], gap_error;                         /* real / calculated spacing of the sheets, and how well it is known. finder_calibrate sets all */
    float gain[COLOURS][SENSORS], log_gain[COLOURS]; /* real / calculated brightness. The log is that of the sensor each colour is first judged by */
    float dim_design; int room_design[3];

    /* used by finder_search only */
    uint64_t n;                                      /* samples gone through */
    int32_t taps[8];                                 /* the filter in whole numbers, two to a word, for even and odd places */
    float taps_sum, base[SENSORS], slope[SENSORS];   /* steady light in the middle of the next STEP samples, and its change over STEP samples */
    float noise[SENSORS], mixed_noise[TIMERS];
    float found_noise;                               /* noise after the finding filter */
    int updates, blocks, busy;                       /* times the noise and the steady light were followed; steps since the last quiet one */
    float dim, huge; int room[3], usual_flight;      /* samples to keep before a dim, a bright and a huge signal; longest flight below 14 um */
    stretch now; uint64_t until, counted; bool open; /* stretch that is not complete yet; end of the one before */

    /* between the two */
    stretch waiting[WAITING]; uint32_t put, got;
    uint32_t newest;                                 /* n, for finder_look */

    uint32_t crowded;                                /* stretches cut in two because signals never stopped */
    uint32_t missed, late;                           /* stretches lost because finder_look was too slow */
} finder;

void finder_start(finder *f, const instrument *ins, const int16_t (*past)[HISTORY], particle_found tell, void *user);
/* Numbers from test spheres. `learn`: the spacing may be off by a tenth, for the run with spheres that finds it. At any time from the main loop. */
void finder_calibrate(finder *f, const float gap[2], const float gain[COLOURS][SENSORS], bool learn);
void finder_search(finder *f, uint64_t taken);       /* in the interrupt: `taken` samples are in `past` since the start */
void finder_finish(finder *f);                       /* no more samples will come */
bool finder_look(finder *f);                         /* in the main loop: work on one stretch; false if none is waiting */

#endif
