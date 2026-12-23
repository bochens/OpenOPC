#include "mass.h"
#include <math.h>
#include <string.h>

void mass_add(mass_t *m, float um, float density, float passes)
{
    float mass = 0.5235988f * density * um * um * um / passes; /* pi / 6 */
    /* Half gets through at 1, 2.5 and 10 um. The powers make the first two as
     * steep as real inlets (spread 1.25) and PM10 as the standard asks (1.5). */
    float a2 = um * um * density, a4 = a2 * a2, a8 = a4 * a4;
    float pm10 = mass / (1 + a4 * 1e-4f);
    m->pm1 += mass / (1 + a8);
    m->pm2_5 += mass / (1 + a8 * 6.5536e-4f); /* 1 / 2.5^8 */
    m->pm10 += pm10;
    m->square += pm10 * pm10;
}

void mass_join(mass_t *to, const mass_t *m)
{
    to->pm1 += m->pm1;
    to->pm2_5 += m->pm2_5;
    to->pm10 += m->pm10;
    to->square += m->square;
    to->cm3 += m->cm3;
}

float mass_error(const mass_t *m) { return sqrtf(m->square) / m->cm3; }

void hour_clear(hour_t *h) { memset(h, 0, sizeof *h); }

void hour_add(hour_t *h, const mass_t *m, float seconds)
{
    mass_join(&h->now, m);
    h->now_s += seconds;
    if (h->now_s < HOUR_BLOCK_S)
        return;
    h->block[h->at] = h->now;
    h->block_s[h->at] = h->now_s;
    h->at = (h->at + 1) % HOUR_BLOCKS;
    h->full += h->full < HOUR_BLOCKS;
    h->now = (mass_t){0};
    h->now_s = 0;
}

float hour_sum(const hour_t *h, mass_t *sum)
{
    float t = h->now_s;
    *sum = h->now;
    for (int k = 1; k <= h->full && t < 3600; k++) { /* the newest first */
        int i = (h->at + HOUR_BLOCKS - k) % HOUR_BLOCKS;
        mass_join(sum, &h->block[i]);
        t += h->block_s[i];
    }
    return t;
}
