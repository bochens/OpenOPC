#include "air.h"
#include <math.h>
#include <string.h>

/* The sensor board and the short averaging add this much to the square of
 * (area / height), in us squared. From tests/chain_test.py. */
#define SPREAD 17.0f

void scatter_clear(scatter_t *f) { memset(f, 0, sizeof *f); }

bool scatter_add(scatter_t *f, float width_us)
{
    int i = (int)(width_us / AIR_BIN_US);
    if (i < 0 || i >= AIR_BINS)
        return false;
    f->n[i]++;
    f->all++;
    return true;
}

float scatter_median(const scatter_t *f)
{
    if (f->all < AIR_LEAST)
        return NAN;
    float want = (float)f->all / 2, below = 0;
    int i = 0;
    while (below + (float)f->n[i] < want)
        below += (float)f->n[i++];
    return AIR_BIN_US * ((float)i + (want - below) / (float)f->n[i]);
}

float air_share(float ref_us, float width_us)
{
    float r = ref_us * ref_us - SPREAD, w = width_us * width_us - SPREAD;
    return r > 1 && w > 1 ? sqrtf(r / w) : NAN;
}
