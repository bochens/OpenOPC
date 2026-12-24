/* Turns pulse heights into particle sizes and counts into concentration. */
#ifndef OPC_SIZING_H
#define OPC_SIZING_H
#include "detector.h"

#define ADC_FULL 4095.0f
#define ADC_VREF 3.3f

/* OpenOPC Light. Other instruments use this code too: their build includes
 * their own design.h before every file. */
#ifndef OPC_DESIGN_H
/* Analog chain, from the board drawings (detector r3, main board r6). */
#define AMP_V_PER_NA 0.000499f             /* 499 kOhm */
#define REST_V 1.0f                        /* detector output in the dark */
#define HIGH_GAIN 16.0f                    /* 1 + 15k / 1k */
#define BINS 20
#define RESPONSE_POINTS 83                 /* in response_table.c */
#endif
#define LO_NA_PER_COUNT (ADC_VREF / ADC_FULL / AMP_V_PER_NA)
#define HI_NA_PER_COUNT (LO_NA_PER_COUNT / HIGH_GAIN)

/* The same light means a larger particle in outdoor air than it does for a
 * calibration sphere, because polystyrene bends light more. So each kind of
 * particle has its own size table. */
typedef enum { PARTICLES_SPHERES, PARTICLES_AIR, PARTICLES_HUMID } particles_t;
#ifndef PARTICLE_KINDS
#define PARTICLE_KINDS 2                   /* tables in response_table.c */
#endif

/* Calculated response, made by tools/make_response_table.py */
typedef struct { const char *name; float na[RESPONSE_POINTS]; } response_t;
extern const float response_um[RESPONSE_POINTS];
extern const response_t response_tables[PARTICLE_KINDS];
extern const float bin_edges_um[BINS + 1];

typedef struct {
    const response_t *table;
    float scale;             /* measured pulse height / calculated height */
    float gain_ratio;        /* high gain / low gain, 16 by design */
    float edge_na[BINS + 1];
} sizing_t;

void sizing_init(sizing_t *s, particles_t kind, float scale, float gain_ratio);
float sizing_na(const sizing_t *s, const pulse_t *p);
float sizing_um(const sizing_t *s, float na);   /* limited to the table's range */
float sizing_response_na(particles_t kind, float um); /* calculated, scale 1 */
int sizing_bin(const sizing_t *s, float na);    /* -1 below, BINS above */

typedef struct {
    uint32_t bin[BINS], below, above, spikes, too_long;
    double width_sum;        /* us, over pulses in the bins */
    uint32_t width_n;
    double hi_sum, lo_sum;   /* to measure the gain ratio */
    uint32_t ratio_n;
} counts_t;

void counts_clear(counts_t *c);
void counts_add(counts_t *c, const sizing_t *s, const pulse_t *p);

/* counts per cm3 of air. volume_cm3 is flow x time. A new particle can't be
 * told apart while the detector is inside another pulse, so only the share of
 * time outside pulses counts: live = 1 - busy / samples. */
float concentration(uint32_t n, float volume_cm3, float live);
#endif
