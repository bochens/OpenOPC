#include "spheres.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SIGNALS (COLOURS * SENSORS)
#define WINDOW 0.4f            /* spheres of one size differ less in brightness (log) */
#define BRIGHT 3.4f            /* log of 30 converter steps: dimmer signals are too rough to learn from */
#define MOSTLY 0.6f            /* so many of the particles must be spheres */
#define UNLIKE 0.25f           /* sensors may disagree this much (log) about the size */

static struct {
    int size, n;
    link_calibration_t present;
    float log_height[SPHERES_ENOUGH][SIGNALS], time[SPHERES_ENOUGH][2]; /* log -1: at its limit or missing */
} s;
static int by[SPHERES_ENOUGH], key; /* key: the signal that they are sorted by */

void spheres_begin(int size, const link_calibration_t *present)
{
    s.size = size;
    s.n = 0;
    s.present = *present;
}

int spheres_seen(void) { return s.n; }

void spheres_add(const particle *p, float speed)
{
    if (p->kind != FULL || s.n == SPHERES_ENOUGH || !(p->height[BLUE][SIDE45] > 1))
        return;
    for (int k = 0; k < SIGNALS; k++) {
        float h = p->height[k / SENSORS][k % SENSORS];
        s.log_height[s.n][k] = h > 1 ? logf(h) : -1;
    }
    for (int k = 0; k < 2; k++)
        s.time[s.n][k] = p->flight[k] * speed / s.present.gap[k];
    s.n++;
}

static int rising(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}
static int dimmer(const void *a, const void *b)
{
    float x = s.log_height[*(const int *)a][key], y = s.log_height[*(const int *)b][key];
    return (x > y) - (x < y);
}

/* How badly the brightness of the sensors fits spheres of this size. Each
 * colour may be off as a whole, by the power of its laser. */
static float unlike(const float seen[SIGNALS], int size, float mean[COLOURS])
{
    float squares = 0;
    int all = 0;
    for (int c = 0; c < COLOURS; c++) {
        const float *want = trio_spheres.log_height[size][c];
        float sum = 0;
        int n = 0;
        for (int k = 0; k < SENSORS; k++)
            if (want[k] > BRIGHT && seen[c * SENSORS + k] > 0)
                sum += seen[c * SENSORS + k] - want[k], n++;
        mean[c] = n ? sum / (float)n : NAN;
        for (int k = 0; k < SENSORS; k++)
            if (want[k] > BRIGHT && seen[c * SENSORS + k] > 0) {
                float d = seen[c * SENSORS + k] - want[k] - mean[c];
                squares += d * d;
                all++;
            }
    }
    return all > COLOURS ? sqrtf(squares / (float)(all - COLOURS)) : NAN;
}

void spheres_end(spheres_result_t *r)
{
    static float list[SPHERES_ENOUGH];
    float seen[SIGNALS], mean[COLOURS], other[COLOURS];
    memset(r, 0, sizeof *r);
    r->seen = s.n;
    /* The spheres: the narrow window of brightness that holds the most particles */
    int full = 0;
    for (int i = 0; i < s.n; i++) {
        by[i] = i;
        full += s.log_height[i][BLUE * SENSORS + VIOLET] < 0;
    }
    /* The violet sensor tells sizes apart best, as long as it is not at its limit */
    key = BLUE * SENSORS + (10 * full > s.n ? SIDE45 : VIOLET);
    qsort(by, (size_t)s.n, sizeof *by, dimmer);
    int first = 0;
    for (int i = 0, j = 0; j < s.n; j++) {
        while (s.log_height[by[j]][key] - s.log_height[by[i]][key] > WINDOW)
            i++;
        if (j - i + 1 > r->kept)
            r->kept = j - i + 1, first = i;
    }
    if (r->kept < SPHERES_LEAST) {
        r->wrong = "Too few spheres. Add drops to the nebulizer, or bring its outlet closer to the inlet.";
        return;
    }
    if ((float)r->kept < MOSTLY * (float)s.n) {
        r->wrong = "Too many other particles. Use clean water and filtered air, and a dryer.";
        return;
    }
    for (int k = 0; k < SIGNALS; k++) {
        int n = 0;
        for (int i = first; i < first + r->kept; i++)
            if (s.log_height[by[i]][k] >= 0)
                list[n++] = s.log_height[by[i]][k];
        qsort(list, (size_t)n, sizeof *list, rising);
        seen[k] = 10 * n > 9 * r->kept ? list[n / 2] : -1;
    }
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < r->kept; i++)
            list[i] = s.time[by[first + i]][k];
        qsort(list, (size_t)r->kept, sizeof *list, rising);
        r->late[k] = list[r->kept / 2] / (k ? trio_spheres.second : trio_spheres.first)[s.size];
    }

    float miss = unlike(seen, s.size, mean), least = miss;
    int best = s.size;
    for (int i = 0; i < trio_spheres.sizes; i++) {
        float m = unlike(seen, i, other);
        if (m < least)
            least = m, best = i;
    }
    if (miss > UNLIKE && least < 0.5f * miss)
        r->like_um = trio_spheres.um[best];

    r->passed = true;
    for (int c = 0; c < COLOURS; c++) {
        r->um[c] = trio_spheres.um[s.size] * expf(mean[c] / trio_spheres.slope[s.size][c]);
        r->passed &= fabsf(r->um[c] / trio_spheres.um[s.size] - 1) <= SIZE_WITHIN;
    }
    r->next = s.present;
    r->next.version = LINK_VERSION;
    r->next.sphere_um = trio_spheres.um[s.size];
    for (int k = 0; k < 2; k++) {
        r->passed &= fabsf(r->late[k] - 1) <= TIME_WITHIN;
        r->next.gap[k] *= r->late[k];
    }
    for (int k = 0; k < SIGNALS; k++) {
        int c = k / SENSORS, n = k % SENSORS;
        if (c != BLUE && n == VIOLET)
            continue;
        float want = trio_spheres.log_height[s.size][c][n];
        r->next.gain[c][n] *= expf(want > BRIGHT && seen[k] > 0 ? seen[k] - want : mean[c]);
    }
    if (r->like_um > 0)
        r->passed = false;
    r->storable = !(r->like_um > 0) && link_calibration_ok(&r->next);
}
