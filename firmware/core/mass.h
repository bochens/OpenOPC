/* PM1, PM2.5 and PM10: the mass of small particles in a cubic metre of air.
 *
 * Each particle counts as a sphere of the size read from its scatter signal and of an
 * assumed density. By convention PM10 means what gets through an inlet that
 * stops half of the particles of 10 um "aerodynamic" size. That is the size of
 * a water drop falling equally fast, size x sqrt(density) here. The same holds
 * for PM2.5 and PM1. */
#ifndef OPC_MASS_H
#define OPC_MASS_H

/* Sums of ug/m3 x cm3. Divided by the air volume they give ug/m3. */
typedef struct {
    float pm1, pm2_5, pm10;
    float square;            /* of each particle's share of PM10, for the error */
    float cm3;
} mass_t;

/* density in g/cm3. passes: the share of such particles that reach the light */
void mass_add(mass_t *m, float um, float density, float passes);
void mass_join(mass_t *to, const mass_t *m);
/* The counting error of PM10, one standard deviation, in ug/m3. It misses what
 * large particles would add of which none happened to come. */
float mass_error(const mass_t *m);

/* A running average over the last hour, in blocks of 5 minutes or longer */
#define HOUR_BLOCKS 12
#define HOUR_BLOCK_S 300.0f
typedef struct {
    mass_t block[HOUR_BLOCKS], now;
    float block_s[HOUR_BLOCKS], now_s;
    int at, full;            /* next block to fill, blocks filled */
} hour_t;

void hour_clear(hour_t *h);
void hour_add(hour_t *h, const mass_t *m, float seconds);
/* Returns the time that is in it, in s: 60 to 65 minutes once that much passed,
 * or the last result if that alone took longer. */
float hour_sum(const hour_t *h, mass_t *sum);
#endif
