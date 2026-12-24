/* Lets the simulation on a computer call scatter.c. Not part of the firmware. */
#include "scatter.h"

typedef struct { particle *out; int n, most; } list;

static void keep(const particle *p, void *user)
{
    list *l = user;
    if (l->n < l->most) l->out[l->n++] = *p;
}

/* samples: [SENSORS][count]. lost: stretches cut in two, and stretches lost */
int bench_run(const int16_t *samples, long count, float speed, particle *out, int most, uint32_t *lost)
{
    static finder f; static int16_t ring[SENSORS][HISTORY]; list l = { out, 0, most };
    finder_start(&f, &trio_design, ring, keep, &l); f.speed = speed;
    for (long n = 0; n < count; n++) {
        for (int c = 0; c < SENSORS; c++) ring[c][n & (HISTORY - 1)] = samples[c * count + n];
        if (n % 64 == 63) { finder_search(&f, (uint64_t)n + 1); while (finder_look(&f)) {} }
    }
    finder_finish(&f); while (finder_look(&f)) {}
    lost[0] = f.crowded; lost[1] = f.missed + f.late;
    return l.n;
}
