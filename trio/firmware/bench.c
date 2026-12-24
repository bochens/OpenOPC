/* Lets the simulation on a computer call scatter.c. Not part of the firmware. */
#include "scatter.h"
#include "spheres.h"

typedef struct { particle *out; int n, most; } list;

static void keep(const particle *p, void *user)
{
    list *l = user;
    if (l->n < l->most) l->out[l->n++] = *p;
}

static link_calibration_t numbers = { .gap = { 1, 1 }, .gain = { { 1, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1 } } };
static bool learn;

/* The calibration that the next runs use: gap[2], then gain[COLOURS][SENSORS] */
void bench_use(const float *gap_gain, bool learning)
{
    for (int k = 0; k < 2; k++) numbers.gap[k] = gap_gain[k];
    for (int k = 0; k < COLOURS * SENSORS; k++) numbers.gain[k / SENSORS][k % SENSORS] = gap_gain[2 + k];
    learn = learning;
}

/* What the counter makes of n particles that are test spheres, row `size` of trio_spheres. Returns whether it would store the result */
bool bench_spheres(const particle *p, int n, float speed, int size, float *gap_gain)
{
    spheres_result_t r; spheres_begin(size, &numbers);
    for (int i = 0; i < n; i++) spheres_add(&p[i], speed);
    spheres_end(&r); if (!r.storable) return false;
    for (int k = 0; k < 2; k++) gap_gain[k] = r.next.gap[k];
    for (int k = 0; k < COLOURS * SENSORS; k++) gap_gain[2 + k] = r.next.gain[k / SENSORS][k % SENSORS];
    return true;
}

/* samples: [SENSORS][count]. lost: stretches cut in two, and stretches lost */
int bench_run(const int16_t *samples, long count, float speed, particle *out, int most, uint32_t *lost)
{
    static finder f; static int16_t ring[SENSORS][HISTORY]; list l = { out, 0, most };
    finder_start(&f, &trio_design, ring, keep, &l); finder_calibrate(&f, numbers.gap, numbers.gain, learn); f.speed = speed;
    for (long n = 0; n < count; n++) {
        for (int c = 0; c < SENSORS; c++) ring[c][n & (HISTORY - 1)] = samples[c * count + n];
        if (n % 64 == 63) { finder_search(&f, (uint64_t)n + 1); while (finder_look(&f)) {} }
    }
    finder_finish(&f); while (finder_look(&f)) {}
    lost[0] = f.crowded; lost[1] = f.missed + f.late;
    return l.n;
}
