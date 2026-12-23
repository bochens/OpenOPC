/* Pulse finding, sizing and counting against the simulated signal. */
#include "capture.h"
#include "check.h"
#include "signal.h"
#include "sizing.h"
#include <math.h>
#include <string.h>

int checks_failed;

static detector_cfg_t cfg = {
    .threshold_sigma_x16 = 96,
    .threshold_min = (int32_t)(0.2f / HI_NA_PER_COUNT * 64 * 0.81f),
    .hi_full = 3900, .lo_full = 2850,
    .width_min_x16 = 96, .width_max_x16 = 640, .length_max = 400,
};

typedef struct {
    counts_t c;
    double live, conc, mean_um;
    uint64_t made;
    float noise;
    uint32_t counted;
} run_t;

#define N 1024
static uint16_t raw_hi[N], raw_lo[N];
static const uint16_t *hi, *lo;
static capture_t cap;

/* The next block, with the samples before it in place */
static void next_block(signal_t *s)
{
    signal_make(s, raw_hi, raw_lo, N);
    capture_block(&cap, raw_hi, raw_lo, &hi, &lo);
}
static float um_list[200000];

static int cmp(const void *a, const void *b)
{
    float d = *(const float *)a - *(const float *)b;
    return (d > 0) - (d < 0);
}

static run_t run_with(particles_t table, signal_t *s, double seconds)
{
    static detector_t d;
    sizing_t z;
    run_t r;
    pulse_t p[64];
    int nu = 0;
    memset(&r, 0, sizeof r);
    s->base_code = signal_ideal_base(s);
    detector_init(&d, &cfg);
    sizing_init(&z, table, 1, 16);
    while (!detector_ready(&d)) {
        next_block(s);
        detector_run(&d, hi, lo, N, p, 64);
    }
    uint64_t samples0 = d.samples, busy0 = d.busy, made0 = s->particles;
    while ((double)(d.samples - samples0) < seconds * 1e6) {
        next_block(s);
        int n = detector_run(&d, hi, lo, N, p, 64);
        for (int i = 0; i < n; i++) {
            counts_add(&r.c, &z, &p[i]);
            if (!(p[i].flags & (PULSE_TOO_LONG | PULSE_TOO_SHORT)) && nu < 200000)
                um_list[nu++] = sizing_um(&z, sizing_na(&z, &p[i]));
        }
    }
    r.live = 1 - (double)(d.busy - busy0) / (double)(d.samples - samples0);
    r.made = s->particles - made0;
    r.counted = r.c.above + r.c.below;
    for (int i = 0; i < BINS; i++)
        r.counted += r.c.bin[i];
    r.conc = r.counted / ((double)(d.samples - samples0) / 1e6 * s->flow * r.live);
    r.noise = detector_noise(&d) * HI_NA_PER_COUNT;
    qsort(um_list, (size_t)nu, sizeof um_list[0], cmp);
    r.mean_um = nu ? um_list[nu / 2] : 0;
    CHECK(d.lost == 0, "lost %u", d.lost);
    return r;
}

static run_t run(signal_t *s, double seconds) { return run_with(s->kind, s, seconds); }

static void sizes_of(particles_t kind)
{
    static const double um[] = {0.2, 0.25, 0.3, 0.35, 0.47, 0.65, 0.87, 1.25, 2, 3, 4.2, 6, 8.5, 10};
    printf("%s\nsize um  found  median um  in its bin  live\n", response_tables[kind].name);
    for (int i = 0; i < 14; i++) {
        signal_t s;
        signal_init(&s, (uint64_t)i);
        s.um = um[i];
        s.kind = kind;
        s.per_cm3 = 300;
        run_t r = run(&s, 10);
        double found = r.conc / 300 * 10 * 300 / (double)r.made;
        sizing_t z;
        sizing_init(&z, kind, 1, 16);
        int b = sizing_bin(&z, sizing_response_na(kind, (float)um[i] * 1.0001f));
        double in = b < BINS ? r.c.bin[b] / (double)r.counted : NAN;
        printf("%6.2f  %5.1f%%  %8.3f  %9.0f%%  %.3f\n", um[i], 100 * found,
               r.mean_um, 100 * in, r.live);
        CHECK_NEAR(found, 1, 0.02);
        CHECK_NEAR(r.mean_um / um[i], 1, um[i] > 0.9 && um[i] < 3.5 ? 0.12 : 0.05);
    }
}

static void sizes(void)
{
    sizes_of(PARTICLES_SPHERES);
    sizes_of(PARTICLES_AIR);
}

/* How small can it still count? */
static void small(void)
{
    static const double um[] = {0.16, 0.18, 0.20, 0.22, 0.25};
    printf("size um  spheres found  outdoor particles found\n");
    for (int i = 0; i < 5; i++) {
        double found[PARTICLE_KINDS];
        for (int k = 0; k < PARTICLE_KINDS; k++) {
            signal_t s;
            signal_init(&s, 40 + (uint64_t)i);
            s.um = um[i];
            s.kind = (particles_t)k;
            s.per_cm3 = 300;
            run_t r = run(&s, 10);
            found[k] = r.conc * 10 / (double)r.made;
        }
        printf("%6.2f  %11.0f%%  %11.0f%%\n", um[i], 100 * found[0], 100 * found[1]);
        CHECK(um[i] < 0.21 || (found[0] > 0.98 && found[1] > 0.98), "%g um missed", um[i]);
        CHECK(found[0] < 1.02 && found[1] < 1.02, "counted twice");
    }
}

/* Outdoor particles look too small in the table for spheres. That is why there
 * are two tables, and why a result must name the one it used. */
static void wrong_table(void)
{
    run_t r[PARTICLE_KINDS];
    for (int t = 0; t < PARTICLE_KINDS; t++) {
        signal_t s;
        signal_init(&s, 70);
        s.um = 0.5;
        s.per_cm3 = 300;
        r[t] = run_with((particles_t)t, &s, 10);
        printf("0.5 um outdoor particles with the table for %s: %.3f um\n",
               response_tables[t].name, r[t].mean_um);
    }
    CHECK_NEAR(r[PARTICLES_AIR].mean_um, 0.5, 0.02);
    CHECK(r[PARTICLES_SPHERES].mean_um < 0.45 && r[PARTICLES_SPHERES].mean_um > 0.35,
          "%g um", r[PARTICLES_SPHERES].mean_um);
}

static void quiet(void)
{
    /* Filtered air: nothing may be counted, whatever the background does. */
    static const struct { double stray, flicker, hum, blue; } t[] = {
        {200, 0, 0, 0.22}, {20, 0, 0, 0.22}, {2000, 0, 0, 0.5},
        {200, 0.0016 * 1.414, 0, 0.22}, {200, 0.008 * 1.414, 0, 0.22},
        {200, 0, 5, 0.22}, {200, 0, 0, 0.9},
    };
    printf("\nfiltered air: stray nA, flicker, hum nA, noise nA -> filter noise nA, counts, rejected in 60 s\n");
    for (int i = 0; i < 7; i++) {
        signal_t s;
        signal_init(&s, 100 + (uint64_t)i);
        s.stray_na = t[i].stray;
        s.flicker = t[i].flicker;
        s.hum_na = t[i].hum;
        s.blue_na = t[i].blue;
        run_t r = run(&s, 60);
        printf("%6.0f %.4f %3.0f %.2f -> %.3f  %u  %u\n", t[i].stray, t[i].flicker, t[i].hum,
               t[i].blue, (double)r.noise, r.counted, r.c.spikes + r.c.too_long);
        CHECK(r.counted <= 1, "%u false", r.counted);
        /* Noise that reached the threshold, but was seen not to be a particle */
        CHECK(r.c.spikes + r.c.too_long <= 6, "%u rejected", r.c.spikes + r.c.too_long);
    }
}

/* The laser goes off: the light drops, and the converter may then give the same
 * number again and again. The finder must settle and stay calm. */
static void still(void)
{
    static detector_t d;
    pulse_t p[64];
    for (int kind = 0; kind < 3; kind++) {
        signal_t s;
        signal_init(&s, 90);
        s.per_cm3 = 100;
        s.hum_na = 2;
        s.base_code = signal_ideal_base(&s);
        detector_init(&d, &cfg);
        for (int i = 0; i < 300; i++) {
            next_block(&s);
            detector_run(&d, hi, lo, N, p, 64);
        }
        uint64_t from = d.samples, busy = d.busy;
        int found = 0;
        for (int i = 0; i < 1500; i++) {
            for (int k = 0; k < N; k++) {
                raw_hi[k] = (uint16_t)(kind == 0 ? 25 : kind == 1 ? 26 + (i * N + k) / 40000 : 25 + (k & 1));
                raw_lo[k] = 100;
            }
            capture_block(&cap, raw_hi, raw_lo, &hi, &lo);
            found += detector_run(&d, hi, lo, N, p, 64);
        }
        double share = (double)(d.busy - busy) / (double)(d.samples - from);
        printf("light off, kind %d: %d found, busy %.4f of the time\n", kind, found, share);
        CHECK(found <= 2 && share < 0.01, "not calm");
    }
}

/* Shaking and lamps make the stray light swing. Small particles on it must
 * still be found, with their size, and nothing else. */
static void swings(void)
{
    static const struct { double hz, na; } t[] = {
        {20, 3}, {50, 3}, {100, 3}, {150, 3}, {200, 3}, {500, 1}, {100, 5}};
    printf("\nstray light swings by -> 0.20 um found, size, false counts in 60 s\n");
    for (int i = 0; i < 7; i++) {
        signal_t s;
        signal_init(&s, 300 + (uint64_t)i);
        s.hum_na = t[i].na;
        s.hum_hz = t[i].hz;
        s.um = 0.20;
        s.per_cm3 = 300;
        run_t r = run(&s, 10);
        double found = r.conc * 10 / (double)r.made;
        signal_init(&s, 400 + (uint64_t)i);
        s.hum_na = t[i].na;
        s.hum_hz = t[i].hz;
        run_t clean = run(&s, 60);
        printf("%3.0f nA at %3.0f Hz  %3.0f%%  %.3f um  %u\n", t[i].na, t[i].hz, 100 * found, r.mean_um, clean.counted);
        CHECK(found > 0.95 && found < 1.02, "%.2f found", found);
        CHECK_NEAR(r.mean_um, 0.2, 0.05);
        CHECK(clean.counted <= 1, "%u false", clean.counted);
    }
}

static void crowded(void)
{
    static const double conc[] = {1, 100, 600, 2000, 5000};
    printf("\nroom air mix: made per cm3, uncorrected, corrected, live\n");
    for (int i = 0; i < 5; i++) {
        signal_t s;
        signal_init(&s, 200 + (uint64_t)i);
        s.per_cm3 = conc[i];
        double sec = i == 0 ? 120 : i == 4 ? 8 : 20;
        run_t r = run(&s, sec);
        double made = (double)r.made / sec;
        printf("%6.0f  %7.1f  %7.1f  %.3f\n", made, r.conc * r.live, r.conc, r.live);
        CHECK_NEAR(r.conc / made, 1, i == 4 ? 0.05 : 0.025);
    }
}

static void speeds(void)
{
    printf("\npulse width us -> found, median of 0.5 um spheres\n");
    for (int i = 0; i < 4; i++) {
        signal_t s;
        double w[] = {15, 18, 25, 36}; /* 36: flow at half speed */
        signal_init(&s, 300 + (uint64_t)i);
        s.um = 0.5;
        s.width_us = w[i];
        s.per_cm3 = 200;
        run_t r = run(&s, 5);
        printf("%4.0f  %.1f%%  %.3f  measured width %.1f\n", w[i],
               100 * r.conc * 5 / (double)r.made, r.mean_um, r.c.width_sum / r.c.width_n);
        CHECK_NEAR(r.conc * 5 / (double)r.made, 1, 0.03);
        CHECK_NEAR(r.mean_um, 0.5, 0.03);
    }
}

static void spikes(void)
{
    signal_t s;
    signal_init(&s, 400);
    s.spikes_per_s = 50;
    run_t r = run(&s, 10);
    printf("\n50 spikes/s for 10 s: %u rejected, %u counted\n", r.c.spikes, r.counted);
    CHECK(r.counted == 0, "%u", r.counted);
    CHECK(r.c.spikes > 400, "%u", r.c.spikes);
}

/* A jump in stray light must not blind the detector for long. */
/* Learning again halfway must not make the concentration read low. */
static void relearn(void)
{
    static detector_t d;
    signal_t s;
    pulse_t p[64];
    signal_init(&s, 700);
    s.um = 0.5;
    s.per_cm3 = 600;
    s.base_code = signal_ideal_base(&s);
    detector_init(&d, &cfg);
    int found = 0;
    uint64_t busy0 = 0, samples0 = 0;
    for (int k = 0; k < 10000; k++) {
        if (k == 1000) {
            busy0 = d.busy;
            samples0 = d.samples;
            found = 0;
        }
        if (k > 1000 && k % 200 == 0) /* a third of the time */
            detector_relearn(&d);
        next_block(&s);
        int n = detector_run(&d, hi, lo, N, p, 64);
        for (int j = 0; j < n; j++)
            found += p[j].flags == 0;
    }
    double t = (double)(d.samples - samples0) / 1e6, live = 1 - (double)(d.busy - busy0) / 1e6 / t;
    printf("learning again 5 times a second: live %.3f, %.0f of 600 per cm3\n", live,
           found / t / live);
    CHECK(live < 0.72, "learning counted as live");
    CHECK_NEAR(found / t / live / 600, 1, 0.05);
}

static void jumps(void)
{
    static const double jump[] = {100, -100, 20, -20};
    for (int i = 0; i < 4; i++) {
        detector_t d;
        signal_t s;
        pulse_t p[64];
        signal_init(&s, 500 + (uint64_t)i);
        s.stray_na = 300;
        s.base_code = signal_ideal_base(&s) - (jump[i] < 0 ? 120 : 0);
        detector_init(&d, &cfg);
        for (int k = 0; k < 200; k++) {
            next_block(&s);
            detector_run(&d, hi, lo, N, p, 64);
        }
        s.stray_na += jump[i];
        for (int k = 0; k < 20; k++) { /* 20 ms to recover */
            next_block(&s);
            detector_run(&d, hi, lo, N, p, 64);
        }
        CHECK(!d.in_pulse, "jump %g: still blind after 20 ms", jump[i]);
        s.um = 0.5;
        s.per_cm3 = 200;
        uint64_t made = s.particles;
        int found = 0;
        for (int k = 0; k < 2000; k++) {
            next_block(&s);
            int n = detector_run(&d, hi, lo, N, p, 64);
            for (int j = 0; j < n; j++)
                found += p[j].flags == 0;
        }
        CHECK_NEAR(found / (double)(s.particles - made), 1, 0.04);
    }
}

/* Saved raw samples must be the ones around the pulse, wherever it falls. */
static void raw(void)
{
    static raw_pulse_t r;
    detector_t d;
    signal_t s;
    pulse_t p[64];
    int got = 0, wanted = 0, alone = 0, good = 0;
    signal_init(&s, 600);
    s.um = 0.5;
    s.per_cm3 = 1000;
    s.base_code = signal_ideal_base(&s);
    detector_init(&d, &cfg);
    capture_init(&cap);
    for (int k = 0; k < 2000; k++) {
        next_block(&s);
        int n = detector_run(&d, hi, lo, N, p, 64);
        for (int j = 0; j < n; j++) {
            capture_want(&cap, &p[j]);
            wanted++;
        }
        while (capture_next(&cap, &r)) {
            got++;
            int top = 0;
            for (int j = 1; j < 48; j++) /* later ones may be the next pulse */
                if (r.hi[j] > r.hi[top])
                    top = j;
            if (r.pulse.length < 45 && r.pulse.width_x16 < 14 * 16) {
                /* one sample against the mean of four. A neighbour's tail in
                 * the window explains the few that differ. */
                alone++;
                good += top > 16 && top < 44 &&
                        fabs(r.hi[top] - detector_hi_level(&d) - r.pulse.height / 4.0) < 60;
            }
        }
    }
    printf("\nraw pulses: %d of %d saved, %d of %d centred\n", got, wanted, good, alone);
    CHECK(good > 0.97 * alone, "%d of %d centred", good, alone);
    CHECK(got >= wanted - 2 && cap.lost == 0, "%d of %d", got, wanted);
}

/* With a name, runs that part only, so that parts can run side by side. */
int main(int argc, char **argv)
{
    static const struct { const char *name; void (*f)(void); } part[] = {
        {"sizes", sizes}, {"wrong_table", wrong_table}, {"small", small}, {"quiet", quiet}, {"swings", swings}, {"still", still}, {"crowded", crowded}, {"speeds", speeds},
        {"spikes", spikes}, {"jumps", jumps}, {"relearn", relearn}, {"raw", raw},
    };
    int ran = 0;
    for (unsigned i = 0; i < sizeof part / sizeof part[0]; i++)
        if (argc < 2 || !strcmp(argv[1], part[i].name)) {
            part[i].f();
            ran++;
        }
    CHECK(ran > 0, "no such part");
    return CHECKS_DONE();
}
