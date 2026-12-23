#include "signal.h"
#include "sizing.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979
#define NOISE_N (1 << 20)
static float noise_table[NOISE_N];

double signal_random(signal_t *s)
{
    s->rng ^= s->rng << 13;
    s->rng ^= s->rng >> 7;
    s->rng ^= s->rng << 17;
    return ((s->rng >> 11) + 0.5) / 9007199254740992.0;
}

void signal_init(signal_t *s, uint64_t seed)
{
    memset(s, 0, sizeof *s);
    s->rng = 0x9E3779B97F4A7C15ull * (seed + 1);
    s->flow = 1;
    s->kind = PARTICLES_AIR;
    s->white_na = 0.11;
    s->blue_na = 0.20;    /* together 0.23 nA */
    s->stray_na = 200;
    s->hum_hz = 100;
    s->light = 1;
    s->width_us = 18;
    s->next = -1;
    if (noise_table[0] == 0)
        for (int i = 0; i < NOISE_N; i++)
            noise_table[i] = (float)(sqrt(-2 * log(signal_random(s))) *
                                     cos(2 * PI * signal_random(s)));
}

static double exponential(signal_t *s) { return -log(signal_random(s)); }

int signal_ideal_base(const signal_t *s)
{
    double lo = (REST_NA + s->stray_na * s->light) / LO_NA_PER_COUNT;
    return (int)lround((16 * lo - 300) / 15);
}

static void add_particle(signal_t *s, double t)
{
    /* Room air: many small particles, few large ones */
    double um = s->um > 0 ? s->um : 0.20 * pow(signal_random(s), -1 / 2.5);
    if (um > 11)
        um = 11;
    if (s->np == 64)
        return;
    double r2 = signal_random(s);      /* place in the jet */
    sim_pulse_t *p = &s->p[s->np++];
    p->t = t;
    p->sigma = s->width_us / 4 / s->flow * (0.95 + 0.15 * r2); /* slower at the edge */
    p->na = s->light * sizing_response_na(s->kind, (float)um) * (1.11 - 0.22 * r2);
    s->particles++;
}

void signal_make(signal_t *s, uint16_t *hi, uint16_t *lo, int count)
{
    double rate = s->per_cm3 * s->flow / 1e6; /* per sample */
    uint32_t a = (uint32_t)(s->rng & (NOISE_N - 1)), b = (uint32_t)(s->rng >> 32 & (NOISE_N - 1));
    signal_random(s);
    if (s->next < 0 && rate > 0)
        s->next = (double)s->n + 60 + exponential(s) / rate;
    for (int i = 0; i < count; i++, s->n++) {
        double t = (double)s->n;
        while (rate > 0 && s->next < t + 60) {
            add_particle(s, s->next);
            s->next += exponential(s) / rate;
        }
        double na = REST_NA + s->stray_na * s->light;
        for (int k = 0; k < s->np; k++) {
            double x = (t - s->p[k].t) / s->p[k].sigma;
            if (x > 8)
                s->p[k--] = s->p[--s->np];
            else if (x > -8)
                na += s->p[k].na * exp(-0.5 * x * x);
        }
        if (s->flicker > 0)
            na += s->flicker * s->stray_na * sin(2 * PI * 0.1 * t + 0.0001 * t);
        if (s->hum_na > 0)
            na += s->hum_na * sin(2 * PI * 1e-6 * s->hum_hz * t);
        if (s->spikes_per_s > 0 && signal_random(s) < s->spikes_per_s / 1e6)
            na += 20;
        float w = noise_table[(a + (uint32_t)i) & (NOISE_N - 1)];
        na += s->white_na * w + s->blue_na * 0.7071 * (w - s->white_before) * 1.0;
        s->white_before = w;
        double l = na / LO_NA_PER_COUNT;
        double h = 16 * l - 15 * s->base_code;
        float e = noise_table[(b + (uint32_t)i) & (NOISE_N - 1)] * 0.7f;
        h += e;
        l += 0.7f * noise_table[(b + 7919 + (uint32_t)i) & (NOISE_N - 1)];
        h = h < 25 ? 25 : h > 4070 ? 4070 : h;
        hi[i] = (uint16_t)lround(h);
        lo[i] = (uint16_t)lround(l < 0 ? 0 : l > 4095 ? 4095 : l);
    }
}
