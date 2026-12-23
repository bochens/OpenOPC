#include "merge.h"
#include "sizing.h"

/* The definitions in design.h and the whole numbers here must agree. */
_Static_assert((int)(BIG_REST_V / ADC_VREF * ADC_FULL) == 3722, "BIG_REST");
_Static_assert((int)(64 * AMP_V_PER_NA / BIG_V_PER_NA + 0.5f) == MERGE_BIG + 1 ||
                   (int)(64 * AMP_V_PER_NA / BIG_V_PER_NA + 0.5f) == MERGE_BIG, "MERGE_BIG");
_Static_assert((int)(REST_V / ADC_VREF * ADC_FULL) == MERGE_TOP - MERGE_DARK, "MERGE_DARK");

#define BIG_REST 3722

void merge_init(merge_t *m) { m->big_rest_q = BIG_REST << 16; }

void merge_run(merge_t *m, const uint16_t *lo, const uint16_t *big, uint16_t *out, int n, int lo_rest)
{
    /* A scatter signal or a step can move the resting level by 2 counts / 1024 at
     * most for each look, small noise is averaged over 8 ms. */
    const int32_t most = 2 << 16;
    int32_t rest = m->big_rest_q;
    for (int i = 0; i < n; i += 8) {
        int32_t e = ((int32_t)big[i] << 16) - rest;
        rest += (e > most ? most : e < -most ? -most : e) / 1024;
    }
    m->big_rest_q = rest;
    int32_t switch_at = lo_rest + MERGE_SWITCH;
    for (int i = 0; i < n; i++) {
        int32_t v = MERGE_TOP - lo[i];
        if (v > switch_at) {
            v = lo_rest + (int32_t)(((int64_t)(rest - ((int32_t)big[i] << 16)) * MERGE_BIG) >> 22);
            /* SIG_BIG follows a little later: never less than SIG_LO shows */
            v = v < switch_at ? switch_at : v > MERGE_FULL ? MERGE_FULL : v;
        }
        out[i] = (uint16_t)v;
    }
}
