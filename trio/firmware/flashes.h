/* OpenOPC Trio: find the flashes of single particles and work out which three belong together.
 *
 * Every particle crosses a green, a red and a violet sheet of light, in this order. Five plain sensors see all three
 * flashes; the sixth sees only violet, and it sees the smallest particles. All six are sampled together.
 *
 * The work is split in two. finder_search looks at every violet sample and must keep up with the converters, so it runs
 * in an interrupt. finder_look measures the flashes it found, which takes longer but happens only when a particle
 * passes. It runs in the main loop, or on a second core.
 *
 * Plain C, no hardware calls, no memory allocation. Not yet run on the board.
 */
#ifndef TRIO_FLASHES_H
#define TRIO_FLASHES_H

#include <stdbool.h>
#include <stdint.h>

enum { RING, SIDE45, SIDE90, SIDE135, TILTED, VIOLET, SENSORS };
enum { GREEN, RED, BLUE, COLOURS };                  /* BLUE is the 405 nm flash */

enum { HISTORY = 16384,                              /* samples kept of each sensor, a power of two: 5.5 ms */
       STEP = 32,                                    /* finder_search works through this many samples at a time */
       TAPS = 7, SPAN = 13, WIDTHS = 8, PHASES = 16, /* stored flash shapes */
       EVEN = 5,
       WAITING = 32,                                 /* stretches that can wait for finder_look, a power of two */
       MAX_FLASHES = 24, MAX_GROUP = 256, MAX_SIGNALS = 16 };

typedef enum {
    SMALL,      /* violet flash only: optical size, no flight time */
    FULL,       /* three flashes that fit one particle: optical and flight-time size */
    UNCLEAR,    /* more than one way to pair the flashes: optical size only */
    DAMAGED     /* bright violet flash without a fitting green and red one */
} particle_kind;

typedef struct {
    particle_kind kind;
    bool clipped;                                    /* at least one sensor hit its limit */
    bool rough;                                      /* too many particles at once: sizes come from the violet flash alone */
    uint64_t time;                                   /* violet crossing, in 1/256 of a sample since the start */
    float flight[2];                                 /* green to red and red to violet, samples; 0 if unknown */
    float height[COLOURS][SENSORS];                  /* converter steps; 0 if not measured, negative if it hit the limit */
    float um;                                        /* best size: brightness and, above 0.6 um, flight time */
    float optical_um;                                /* size from brightness alone */
    float flight_um;                                 /* size of a water drop with this flight time; 0 if unknown or below 0.45 um */
    float misfit;                                    /* how badly the best round, even particle fits its brightness; -1 if not tested */
} particle;

/* Numbers of one instrument. tables.c holds the calculated ones; calibration replaces them. */
typedef struct {
    float find[TAPS];                                /* filter that finds a violet flash */
    float unlike[TAPS][TAPS];                        /* undoes the likeness of the noise in neighbouring samples */
    float even[EVEN];                                /* makes the ring exactly as fast as the 45 degree sensor; from calibration */
    struct {
        float shape[WIDTHS][PHASES][SPAN];           /* flash of height 1 as the converter sees it */
        float project[WIDTHS][PHASES][TAPS];         /* best estimate of its height: sum of project x samples */
        float weight[WIDTHS][PHASES];                /* 1 / (error of that height)^2, for noise of 1 step */
    } pulse[3];                                      /* ring and 45; violet; the other three, which are slower */
    float mix[3][SENSORS];                           /* timing: ring + 45. Ring at its limit: 45. Both at it: the rest */
    int usual[3];                                    /* width of a dim flash, for each of these */
    int limit;                                       /* converter steps at which a sensor counts as at its limit */
    int sizes; const float *um, *first, *second;     /* flight times (samples) against flight-time size */
    const float (*bright)[2];                        /* log of green and red brightness on the mixed angle sensors */
    int steps; const float *small_um, *small_log;    /* log violet height against optical size, rising */
    int fit_sizes, materials, signals;               /* table for the brightness fit */
    const float *fit_log_um;                         /* [fit_sizes] */
    const uint8_t (*fit_signal)[2];                  /* colour and sensor of each signal */
    const int16_t *fit;                              /* log height x 1000 + 3000, [fit_sizes][materials][signals] */
    const int16_t (*fit_range)[2][MAX_SIGNALS];      /* smallest and largest of all materials, [fit_sizes] */
} instrument;

extern const instrument trio_design;

typedef struct {                                     /* samples in which finder_search saw something */
    uint64_t from, count_from, count_to;             /* violet flashes outside the last two belong to another stretch */
    int n;
    float base[SENSORS], noise[SENSORS], mixed_noise[3], found_noise;
} stretch;

typedef void (*particle_found)(const particle *p, void *user);

typedef struct {
    const instrument *ins;
    const int16_t (*past)[HISTORY];                  /* [SENSORS]; sample n is at n % HISTORY. The converter fills this */
    particle_found tell; void *user;
    float speed;                                     /* air speed / design speed, from the pressure sensor */

    /* used by finder_search only */
    uint64_t n;                                      /* samples gone through */
    int32_t taps[8];                                 /* the filter in whole numbers, two to a word, for even and odd places */
    float taps_sum, base[SENSORS], noise[SENSORS], mixed_noise[3];
    float found_noise;                               /* noise after the finding filter */
    int updates;
    float dim; int room[2];                          /* samples to keep before a dim and before a bright flash */
    stretch now; uint64_t until, counted; bool open; /* stretch that is not complete yet; end of the one before */

    /* between the two */
    stretch waiting[WAITING]; uint32_t put, got;
    uint32_t newest;                                 /* n, for finder_look */

    uint32_t crowded;                                /* stretches cut in two because flashes never stopped */
    uint32_t missed, late;                           /* stretches lost because finder_look was too slow */
} finder;

void finder_start(finder *f, const instrument *ins, const int16_t (*past)[HISTORY], particle_found tell, void *user);
void finder_search(finder *f, uint64_t taken);       /* in the interrupt: `taken` samples are in `past` since the start */
void finder_finish(finder *f);                       /* no more samples will come */
bool finder_look(finder *f);                         /* in the main loop: work on one stretch; false if none is waiting */

#endif
