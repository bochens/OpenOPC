/* Simulated detector signal: what the two converter channels would read.
 *
 * Numbers come from a calculated model of the instrument.
 * They are calculated, so passing tests against them shows that the code is
 * right for the instrument as designed, not as built.
 */
#ifndef SIGNAL_H
#define SIGNAL_H
#include <stdbool.h>
#include <stdint.h>
#include "sizing.h"

#define REST_NA (REST_V / AMP_V_PER_NA) /* the detector's level in the dark */

typedef struct { double t, sigma, na; } sim_pulse_t;

typedef struct {
    /* set these */
    double per_cm3, flow;     /* particles and sample flow, cm3/s */
    double um;                /* size of every particle, or 0 for room air */
    particles_t kind;         /* what they are made of */
    double white_na, blue_na; /* amplifier noise, rms */
    double stray_na;
    double flicker;           /* 100 kHz sine, share of the stray light */
    double hum_na, hum_hz;    /* a slow sine */
    double spikes_per_s;      /* one-sample electrical spikes of 20 nA */
    double light;             /* laser light, 1 = as designed */
    double width_us;          /* 1/e2 full width at 1 cm3/s */
    int base_code;            /* BASE_SET */
    /* results */
    uint64_t particles;
    /* internal */
    uint64_t n;
    double next;
    sim_pulse_t p[64];
    int np;
    uint64_t rng;
    float white_before;
} signal_t;

void signal_init(signal_t *s, uint64_t seed);
void signal_make(signal_t *s, uint16_t *hi, uint16_t *lo, int count);
double signal_random(signal_t *s);
/* BASE_SET that puts the high-gain level at 300 counts */
int signal_ideal_base(const signal_t *s);
#endif
