/* Adds up the particles of one result: size classes, density, shape and mass.
 *
 * Particles with a flight time weigh what brightness and flight time say
 * together. The others get the usual density of the same air: the middle one of
 * all timed particles, by mass. If too few were timed, it is the `density`
 * setting. */
#ifndef TRIO_RESULTS_H
#define TRIO_RESULTS_H
#include "mass.h"
#include "scatter.h"
#include <stdbool.h>
#include <stdint.h>

#define CLASSES 24             /* from 0.1 to 10 um, 12 in every decade */
#define FINE 150               /* for the mass: 60 in every decade, from 0.1 um */
#define DENSITIES 64           /* 0.25 to 8 g/cm3, in equal steps of its logarithm */
#define DENSITY_FROM 30        /* timed particles needed to trust their density */

typedef struct {
    uint32_t count[CLASSES], below, above;
    uint32_t timed, unclear, damaged, rough;
    uint32_t shaped, odd;      /* particles tested for being round, and those that are not */
    uint32_t weighed;          /* particles in the density */
    float density[DENSITIES];  /* mass at each density */
    uint32_t fine[FINE];       /* particles without a flight time */
    mass_t mass;               /* particles with one */
} results_t;

void results_clear(results_t *r);
/* speed_known: the flight times can be used */
void results_add(results_t *r, const particle *p, bool speed_known);
uint32_t results_total(const results_t *r);
/* The usual density in g/cm3, or NAN if too few particles say something */
float results_density(const results_t *r);
/* Mass of all particles. cm3: the air they came in */
mass_t results_mass(const results_t *r, float density, float cm3);
/* The lower edge of class i. i = CLASSES gives the upper edge of the last. */
float results_edge(int i);
#endif
