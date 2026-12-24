#include "results.h"
#include <math.h>
#include <string.h>

#define NOT_ROUND 40.0f        /* misfit. Large round particles fit worse */
#define NOT_ROUND_LARGE 90.0f  /* from 1 um */
#define SHAPE_FROM 0.5f        /* um */

void results_clear(results_t *r) { memset(r, 0, sizeof *r); }

float results_edge(int i) { return 0.1f * powf(10, (float)i / 12); }

static int place(float x, float from, float per_decade)
{
    return (int)floorf(log10f(x / from) * per_decade);
}

void results_add(results_t *r, const particle *p, bool speed_known)
{
    int k = place(p->um, 0.1f, 12);
    if (k < 0)
        r->below++;
    else if (k >= CLASSES)
        r->above++;
    else
        r->count[k]++;
    r->unclear += p->kind == UNCLEAR;
    r->damaged += p->kind == DAMAGED;
    r->rough += p->rough;
    if (p->misfit >= 0 && p->um >= SHAPE_FROM) {
        r->shaped++;
        r->odd += p->misfit > (p->um < 1 ? NOT_ROUND : NOT_ROUND_LARGE);
    }

    if (speed_known && p->kind == FULL && p->flight_um > 0) {
        float ratio = p->flight_um / p->um, density = ratio * ratio;
        density = density < 0.25f ? 0.25f : density > 8 ? 8 : density;
        r->timed++;
        mass_add(&r->mass, p->um, density, 1);
        if (p->flight_um > 0.7f && p->flight_um < 1.6f && p->optical_um > 0) {
            ratio = p->flight_um / p->optical_um;
            density = ratio * ratio;
            k = (int)(log2f(density * 4) * (DENSITIES / 5.0f));
            k = k < 0 ? 0 : k >= DENSITIES ? DENSITIES - 1 : k;
            r->density[k] += density * p->optical_um * p->optical_um * p->optical_um;
            r->weighed++;
        }
        return;
    }
    k = place(p->um, 0.1f, 60);
    r->fine[k < 0 ? 0 : k >= FINE ? FINE - 1 : k]++;
}

uint32_t results_total(const results_t *r)
{
    uint32_t n = r->below + r->above;
    for (int i = 0; i < CLASSES; i++)
        n += r->count[i];
    return n;
}

float results_density(const results_t *r)
{
    float all = 0, sum = 0;
    if (r->weighed < DENSITY_FROM)
        return NAN;
    for (int i = 0; i < DENSITIES; i++)
        all += r->density[i];
    for (int i = 0; i < DENSITIES; i++) {
        float next = sum + r->density[i];
        if (next >= all / 2 && r->density[i] > 0) /* within the step, by its share */
            return 0.25f * exp2f(((float)i + (all / 2 - sum) / r->density[i]) * (5.0f / DENSITIES));
        sum = next;
    }
    return NAN;
}

mass_t results_mass(const results_t *r, float density, float cm3)
{
    mass_t sum = r->mass;
    for (int i = 0; i < FINE; i++) {
        if (!r->fine[i])
            continue;
        mass_t one = {0};
        float n = (float)r->fine[i];
        mass_add(&one, 0.1f * powf(10, ((float)i + 0.5f) / 60), density, 1);
        sum.pm1 += n * one.pm1;
        sum.pm2_5 += n * one.pm2_5;
        sum.pm10 += n * one.pm10;
        sum.square += n * one.square;
    }
    sum.cm3 = cm3;
    return sum;
}
