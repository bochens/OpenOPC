/* See flashes.h. The steps:
 *
 *  1. Every sample: a short filter shaped like a flash runs over the violet sensor. A peak above 6.3 times the noise
 *     opens a stretch of samples, long enough before and after for the slowest particle. The steady light and the noise
 *     are followed with one sample in 64.
 *  2. When a stretch is complete, take the largest flash first, subtract its shape, and look again. Next to a much
 *     larger flash a second one must also exceed 2 % of it, and just after it 0.4 %, because real amplifiers settle slowly.
 *  3. For each violet flash, try every pair of earlier flashes as its green and red ones. Both flight times must fit one
 *     size at the present air speed, and the brightness must fit that size roughly.
 *  4. A flash belongs to one particle only. If two particles want the same one, or two choices fit about equally well,
 *     no flight time is reported. The same if a bright particle without a partner is close enough for a swap.
 *
 * finder_search does step 1 in an interrupt, finder_look the rest in the main loop. At 480 MHz there are 160 clock
 * cycles for each sample, so step 1 uses whole numbers and the processor's two-at-once multiplications.
 */
#include "flashes.h"

#include <math.h>
#include <string.h>

#if defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

#define FIND_AT 6.3f              /* noise widths; one false count in about five minutes */
#define NEXT_TO 0.02f             /* a flash next to a larger one must exceed this share of it */
#define SOON_AFTER 0.004f         /* and this share for SETTLE samples after it */
#define SETTLE 16
#define SPEED_SPREAD 0.003f       /* air speed differs this much between particles */
#define GAP_ERROR 0.002f          /* spacing of the sheets, after calibration */
#define BAD_FIT 12.0f
#define EXPECT_ALL 0.45f          /* um: above this, a particle must show a green and a red flash */
#define DENSITY_ROOT 1.2247f      /* square root of 1.5, the usual density of outdoor particles */
#define DENSITY_SPREAD 0.25f      /* how much the logarithm of the density varies */
#define FIT_FROM 0.18f            /* um: below this the angle sensors see too little */
#define TRUST 0.15f               /* brightness is trusted to 15 %: the table is coarse and real particles are not perfect spheres */
#define ROUGHLY 2.7f              /* brightness may differ by a factor of 15 from that of an ordinary particle of the same flight time */
#define EDGE 6                    /* samples added to each end of a stretch */
#define APART 8                   /* a flash this soon after a stretch still belongs to it */
#define FOLLOW 2                  /* follow the steady light and the noise every second time, so with one sample in 64 */
#define QUIET 4096                /* samples used to learn the noise before anything is counted */
#define HURRY (HISTORY / 2)       /* a stretch that had to wait this long, 2.7 ms, is measured without the fit over all angles */
#define LATEST 256                /* samples the converter may be ahead of finder_search */

typedef struct { float t, height, error, snr, width, log_height; } flash;
typedef struct { flash violet; bool clipped; float fit, second_best, flight_um, optical_um; int g, r; } candidate;

/* Within 0.0001 of the true logarithm. The library's version takes several times longer. */
static float quick_log(float x)
{
    union { float f; uint32_t u; } v = { x };
    int e = (int)(v.u >> 23) - 127; v.u = (v.u & 0x7fffff) | 0x3f800000; float m = v.f;
    return -1.73675974f + m * (2.80698053f + m * (-1.45519477f + m * (0.44050274f - 0.05545931f * m))) + 0.69314718f * e;
}

/* Within 0.02 % of the true value, for x from -80 to 80. */
static float quick_exp(float x)
{
    x = x * 1.44269504f + 127.0f; int e = (int)x; x -= e;
    union { uint32_t u; float f; } v = { (uint32_t)e << 23 };
    return v.f * (0.99989669f + x * (0.69639055f + x * (0.22451634f + x * 0.07908570f)));
}

/* ---- in the interrupt: every sample ------------------------------------------------------------------------------ */

#define WHOLE 8192.0f             /* the filter's numbers are stored as multiples of 1/8192; they must stay below 4 */

static inline int32_t two(const int16_t *x) { int32_t v; memcpy(&v, x, sizeof v); return v; }

#if defined(__ARM_FEATURE_DSP)
static inline int32_t mac(int32_t a, int32_t b, int32_t sum) { return __smlad(a, b, sum); }
#else
static inline int32_t mac(int32_t a, int32_t b, int32_t sum) { return sum + (int16_t)a * (int16_t)b + (a >> 16) * (b >> 16); }
#endif

#if defined(__ARM_FEATURE_DSP)
static inline uint32_t above2(uint32_t a, uint32_t b) { return __uqsub16(a, b); }
static inline int32_t part_low(int32_t a, uint32_t b) { return __smlawb(a, (int32_t)b, 0); }
static inline int32_t part_high(int32_t a, uint32_t b) { return __smlawt(a, (int32_t)b, 0); }
#else
/* How far each half of a is above the same half of b, 0 if it is below. */
static inline uint32_t above2(uint32_t a, uint32_t b)
{
    uint32_t l = a & 0xffff, m = b & 0xffff, h = a >> 16, k = b >> 16;
    return (l > m ? l - m : 0) | (h > k ? h - k : 0) << 16;
}
/* a times the low or the high half of b, divided by 65536 */
static inline int32_t part_low(int32_t a, uint32_t b) { return (int32_t)((int64_t)a * (int16_t)b >> 16); }
static inline int32_t part_high(int32_t a, uint32_t b) { return (int32_t)((int64_t)a * (int16_t)(b >> 16) >> 16); }
#endif

/* The filter over x[0] to x[6]. */
static inline int32_t filter(const int16_t *x, const int32_t *c) { return mac(two(x), c[0], mac(two(x + 2), c[1], mac(two(x + 4), c[2], x[6] * (int16_t)c[3]))); }

/* Is the filter above `top` at any of the eight places that start at x? */
static inline bool any_above(const int16_t *x, const int32_t *c, int32_t top)
{
    int32_t p = two(x), q = two(x + 2), r = two(x + 4), s, sign = 0;
    const int32_t c0 = c[0], c1 = c[1], c2 = c[2], c3 = c[3], d0 = c[4], d1 = c[5], d2 = c[6], d3 = c[7];
#define PLACES(p, q, r, s) sign |= top - mac(p, c0, mac(q, c1, mac(r, c2, mac(s, c3, 0)))); sign |= top - mac(p, d0, mac(q, d1, mac(r, d2, mac(s, d3, 0))));
    s = two(x + 6);  PLACES(p, q, r, s)
    p = two(x + 8);  PLACES(q, r, s, p)
    q = two(x + 10); PLACES(r, s, p, q)
    r = two(x + 12); PLACES(s, p, q, r)
#undef PLACES
    return sign < 0;
}

void finder_start(finder *f, const instrument *ins, const int16_t (*past)[HISTORY], particle_found tell, void *user)
{
    memset(f, 0, sizeof *f);
    f->ins = ins; f->past = past; f->tell = tell; f->user = user; f->speed = 1.0f;
    for (int c = 0; c < SENSORS; c++) f->noise[c] = 2.0f;
    f->found_noise = 5.0f;
    int i = 0, k03 = 0; while (i < ins->sizes - 1 && ins->um[i] < 0.55f) i++;
    while (k03 < ins->steps - 1 && ins->small_um[k03] < 0.3f) k03++;
    f->dim = quick_exp(ins->small_log[k03]);
    f->room[0] = (int)(ins->first[i] + ins->second[i]) + EDGE; f->room[1] = (int)(ins->first[ins->sizes - 1] + ins->second[ins->sizes - 1]) + EDGE;
    f->n = STEP + TAPS / 2;                                                           /* so that the filter reads whole words */
    int32_t k[TAPS + 2] = {0};
    for (i = 0; i < TAPS; i++) { k[i + 1] = lroundf(WHOLE * ins->find[i]); f->taps_sum += k[i + 1]; }
    for (i = 0; i < 4; i++) {
        f->taps[i] = (int32_t)((uint32_t)(k[2 * i + 1] & 0xffff) | (uint32_t)k[2 * i + 2] << 16);
        f->taps[i + 4] = (int32_t)((uint32_t)(k[2 * i] & 0xffff) | (uint32_t)k[2 * i + 1] << 16);
    }
}

static void hand_over(finder *f, uint64_t until, uint64_t count_to)
{
    stretch *s = &f->now; uint32_t put = f->put;
    s->n = (int)(until - s->from); s->count_to = f->counted = count_to; s->found_noise = f->found_noise; f->open = false;
    memcpy(s->base, f->base, sizeof s->base); memcpy(s->noise, f->noise, sizeof s->noise); memcpy(s->mixed_noise, f->mixed_noise, sizeof s->mixed_noise);
    if (put - __atomic_load_n(&f->got, __ATOMIC_ACQUIRE) >= WAITING) { f->missed++; return; }
    f->waiting[put % WAITING] = *s;
    __atomic_store_n(&f->put, put + 1, __ATOMIC_RELEASE);
}

/* A violet flash at sample p. A dim one comes from a particle too small to lag behind the air, so its other two flashes
   are close by. A bright one needs more room: before it for its own flashes, after it for those of a slower neighbour. */
static void saw(finder *f, uint64_t p, float height)
{
    const bool bright = height > f->dim; const unsigned back = (unsigned)f->room[bright];
    uint64_t from = p > back ? p - back : 0, until = p + 4 + (bright ? back : EDGE);
    if (f->open) {
        if (from > f->now.from) from = f->now.from;
        if (until < f->until) until = f->until;
        if (until - from > MAX_GROUP) { hand_over(f, f->until, p); f->crowded++; from = p > back ? p - back : 0; }
    }
    if (!f->open) { f->open = true; f->now.count_from = from > f->counted ? from : f->counted; }
    f->now.from = from; f->until = until;
}

/* Follow the steady light and the noise with one sample. */
static void follow(finder *f, float a)
{
    const instrument *ins = f->ins; float d[SENSORS];
    if (f->updates < 2048) f->updates++;
    float slow = f->updates < 32 ? 1.0f / 16 : 1.0f / (f->updates - 16), base_slow = slow < 1.0f / 256 ? 1.0f / 256 : slow;
    float z = fabsf(a), lim = 3 * f->found_noise; if (z > lim) z = lim;
    f->found_noise += slow * (1.2545f * z - f->found_noise);
    for (int c = 0; c < SENSORS; c++) {
        float x = f->past[c][f->n & (HISTORY - 1)] - f->base[c]; lim = 3 * f->noise[c];
        x = x > lim ? lim : x < -lim ? -lim : x; d[c] = x;
        f->base[c] += base_slow * x; f->noise[c] += slow * (1.2545f * fabsf(x) - f->noise[c]);
    }
    for (int m = 0; m < 3; m++) {
        float s = 0; for (int c = 0; c < VIOLET; c++) s += ins->mix[m][c] * d[c];
        f->mixed_noise[m] += slow * (1.2533f * fabsf(s) - f->mixed_noise[m]);
    }
}

void finder_search(finder *f, uint64_t taken)
{
    enum { BEFORE = TAPS / 2 + 1, SEEN = BEFORE + STEP + TAPS / 2 + 1 };               /* samples needed around STEP places */
    int16_t joined[SEEN + 1];
    if (f->updates == 0) { if (taken == 0) return; for (int c = 0; c < SENSORS; c++) f->base[c] = f->past[c][0]; }
    while (taken >= f->n + STEP + BEFORE) {
        unsigned at = (unsigned)(f->n - BEFORE) & (HISTORY - 1); const int16_t *x = &f->past[VIOLET][at];
        if (at + SEEN > HISTORY) {                                                      /* the end of the ring lies in between */
            for (int i = 0; i < SEEN; i++) joined[i] = f->past[VIOLET][(at + i) & (HISTORY - 1)];
            x = joined;
        }
        float level = f->taps_sum * f->base[VIOLET]; int32_t top = (int32_t)(level + WHOLE * FIND_AT * f->found_noise);
        if (f->n > QUIET)
            for (int i = 0; i < STEP; i += 8) if (any_above(x + 1 + i, f->taps, top))
                for (int j = i; j < i + 8; j++) {
                    int32_t a = filter(x + 1 + j, f->taps);
                    if (f->open && f->n + j > f->until + APART) hand_over(f, f->until, f->until);
                    if (a > top && a >= filter(x + j, f->taps) && a > filter(x + 2 + j, f->taps)) saw(f, f->n + j, (a - level) * (1 / WHOLE));
                }
        if (!f->open && f->n / STEP % FOLLOW == 0) follow(f, (filter(x + 1, f->taps) - level) * (1 / WHOLE));
        f->n += STEP;
        if (f->open && f->until + APART < f->n) hand_over(f, f->until, f->until);
        __atomic_store_n(&f->newest, (uint32_t)taken, __ATOMIC_RELEASE);
    }
}

void finder_finish(finder *f)
{
    if (f->open) { uint64_t end = f->until < f->n ? f->until : f->n; hand_over(f, end, end); }
}

/* ---- in the main loop: one stretch of samples ---------------------------------------------------------------------- */

enum { PAD = 12 };                /* zeros on both sides, so that the filters may read past the ends */
static float y_[MAX_GROUP + 2 * PAD], score_[MAX_GROUP + 2 * PAD], floor_[MAX_GROUP];
static float *const y = y_ + PAD, *const score = score_ + PAD;

static inline float dot7(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6];
}

/* The four stored shapes around this time and width, and how much of each to take. */
typedef struct { const float *a, *b, *c, *d; float wa, wb, wc, wd, part, share; int i; } between;

static between shapes_near(const instrument *ins, int kind, float width, float t)
{
    between s; s.i = (int)(t + PAD + 0.5f) - PAD;
    float p = (t - s.i + 0.5f) * PHASES - 0.5f; int q = p < 0 ? 0 : (int)p, w = (int)width;
    if (q > PHASES - 2) q = PHASES - 2;
    if (w > WIDTHS - 2) w = WIDTHS - 2;
    float r = p - q, u = width - w;
    s.a = ins->pulse[kind].shape[w][q]; s.b = ins->pulse[kind].shape[w][q + 1]; s.c = ins->pulse[kind].shape[w + 1][q]; s.d = ins->pulse[kind].shape[w + 1][q + 1];
    s.wa = (1 - u) * (1 - r); s.wb = (1 - u) * r; s.wc = u * (1 - r); s.wd = u * r; s.part = r; s.share = u;
    return s;
}

/* Height, time and width of a bright flash, better than the stored steps: least squares, three rounds. */
static void refine(const instrument *ins, int kind, int lo, int hi, flash *f)
{
    enum { CUT = (SPAN - TAPS) / 2 };
    int i = (int)(f->t + PAD + 0.5f) - PAD;
    if (i - TAPS / 2 < lo || i + TAPS / 2 >= hi) return;
    for (int round = 0; round < 3; round++) {
        float d[4][TAPS], e[3][TAPS], m[3][4]; between s = shapes_near(ins, kind, f->width, f->t);
        const float *v = &y[s.i - TAPS / 2], h = f->height, hp = h * PHASES;
        for (int k = 0; k < TAPS; k++) {                                                /* shape, and how it changes with time and width */
            float a = s.a[k + CUT], b = s.b[k + CUT], c = s.c[k + CUT], g = s.d[k + CUT], ab = a + s.part * (b - a), cg = c + s.part * (g - c), now = ab + s.share * (cg - ab);
            d[0][k] = now; d[1][k] = hp * ((1 - s.share) * (b - a) + s.share * (g - c)); d[2][k] = h * (cg - ab); d[3][k] = v[k] - h * now;
        }
        for (int a = 0; a < 3; a++) {
            for (int k = 0; k < TAPS; k++) e[a][k] = dot7(ins->unlike[k], d[a]);
            for (int b = a; b < 4; b++) m[a][b] = dot7(e[a], d[b]);
        }
        /* solve; the sums are the same above and below the diagonal */
        if (m[0][0] < 1e-9f) return;
        float r1 = m[0][1] / m[0][0], r2 = m[0][2] / m[0][0];
        float a11 = m[1][1] - r1 * m[0][1], a12 = m[1][2] - r1 * m[0][2], a13 = m[1][3] - r1 * m[0][3];
        float a22 = m[2][2] - r2 * m[0][2], a23 = m[2][3] - r2 * m[0][3];
        if (a11 < 1e-9f) return;
        float r3 = a12 / a11; a22 -= r3 * a12; a23 -= r3 * a13;
        if (a22 < 1e-9f) return;
        float z = a23 / a22, x = (a13 - a12 * z) / a11, dh = (m[0][3] - m[0][1] * x - m[0][2] * z) / m[0][0];
        f->height += dh; f->t += x > 0.3f ? 0.3f : x < -0.3f ? -0.3f : x; f->width += z > 1 ? 1 : z < -1 ? -1 : z;
        if (f->width < 0) f->width = 0;
        if (f->width > WIDTHS - 1) f->width = WIDTHS - 1;
        if (fabsf(f->t - i) > 1.2f) f->t = i;
    }
}

/* Height and time of a flash near sample i. */
static void measure(const instrument *ins, int kind, int lo, int hi, int i, bool bright, float noise, flash *out)
{
    int bw = ins->usual[kind], bp = 0; float best = -1, s[WIDTHS][PHASES]; const float *v = &y[i - TAPS / 2];
#define TRY(w, p) { float a = dot7(ins->pulse[kind].project[w][p], v); s[w][p] = a > 0 ? a * a * ins->pulse[kind].weight[w][p] : 0; if (s[w][p] > best) best = s[w][p], bw = w, bp = p; }
    const int usual = bw;
    for (int p = 0; p < PHASES; p++) TRY(usual, p)
    if (bright) {                                                                     /* other widths, at about the same time */
        const int first = bp > 0 ? bp - 1 : 0, last = bp < PHASES - 1 ? bp + 1 : bp;
        for (int w = 0; w < WIDTHS; w++) if (w != usual) for (int p = first; p <= last; p++) TRY(w, p)
    }
#undef TRY
    float step = 0;
    if (!bright && bp > 0 && bp < PHASES - 1) {
        float a = s[bw][bp - 1], b = s[bw][bp], c = s[bw][bp + 1], d = a - 2 * b + c;
        if (d < 0) step = 0.5f * (a - c) / d;
    }
    out->t = i + (bp + step + 0.5f) * (1.0f / PHASES) - 0.5f;
    out->width = bw;
    out->height = sqrtf(best / ins->pulse[kind].weight[bw][bp]);
    out->snr = sqrtf(best) / noise;
    if (bright) {                                                                     /* next to another flash the fit can run away */
        const flash plain = *out; refine(ins, kind, lo, hi, out);
        if (!(out->height > 0.5f * plain.height && out->height < 2 * plain.height)) *out = plain;
    }
}

/* All flashes in y[lo..hi), largest first, then sorted by time. */
static int flashes(const instrument *ins, int kind, int lo, int hi, float noise, float found_noise, flash *out)
{
    enum { NEAR = SPAN / 2 + TAPS / 2 + 1 };
    int count = 0, first = lo, last = hi - 1; const float least = FIND_AT * found_noise;
    for (int i = lo; i < hi; i++) floor_[i] = least;
    memset(y + lo - PAD, 0, PAD * sizeof *y); memset(y + hi, 0, PAD * sizeof *y);
    while (count < MAX_FLASHES) {
        for (int i = first; i <= last; i++) score[i] = dot7(ins->find, &y[i - TAPS / 2]);
        int at = -1; float top = least;
        for (int i = lo + 1; i < hi - 1; i++) {
            float a = score[i];
            if (a > top && a > floor_[i] && a >= score[i - 1] && a > score[i + 1]) top = a, at = i;
        }
        if (at < 0) break;
        flash *f = &out[count];
        measure(ins, kind, lo, hi, at, top > 30 * found_noise, noise, f);
        if (!(f->height > 0)) break;
        f->error = f->snr > 217 ? 0.006f : 1.3f / f->snr;                              /* samples */
        f->log_height = quick_log(f->height);
        between s = shapes_near(ins, kind, f->width, f->t); const float h = f->height, wa = h * s.wa, wb = h * s.wb, wc = h * s.wc, wd = h * s.wd;
        for (int k = 0, j = s.i - SPAN / 2; k < SPAN; k++, j++) if (j >= lo && j < hi) y[j] -= wa * s.a[k] + wb * s.b[k] + wc * s.c[k] + wd * s.d[k];
        /* a second flash close to this one has to be clearly brighter than what the subtraction can leave behind */
        const float near = NEXT_TO * top, after = SOON_AFTER * top;
        if (near > least) for (int side = -1; side <= 1; side += 2) {
            float need = near * quick_exp(-(fabsf(at + side - f->t) - 0.6f) * (1 / 0.75f)); if (need > near) need = near;
            for (int i = at + side; i >= lo && i < hi && need > least; i += side, need *= 0.2636f) if (floor_[i] < need) floor_[i] = need;
        }
        if (after > least) for (int i = at + 1; i < hi && i <= at + SETTLE; i++) if (floor_[i] < after) floor_[i] = after;
        floor_[at] = 1e30f;
        first = at - NEAR > lo ? at - NEAR : lo; last = at + NEAR < hi ? at + NEAR : hi - 1;
        count++;
    }
    for (int i = 1; i < count; i++) { flash f = out[i]; int j = i; while (j > 0 && out[j - 1].t > f.t) out[j] = out[j - 1], j--; out[j] = f; }
    return count;
}

/* Size that fits both flight times best, with the air speed free within its spread. Returns the misfit. */
static float flight_size(const instrument *ins, float speed, const flash *g, const flash *r, const flash *v, int *best, float *um)
{
    float a = (r->t - g->t) * speed, b = (v->t - r->t) * speed, low = 1e9f, miss[3] = {0}; int i = 0; const int n = ins->sizes;
    const float w1 = 1 / (g->error * g->error + r->error * r->error + GAP_ERROR * GAP_ERROR * a * a);
    const float w2 = 1 / (r->error * r->error + v->error * v->error + GAP_ERROR * GAP_ERROR * b * b), w0 = 1 / (SPEED_SPREAD * SPEED_SPREAD);
#define MISS(k, e) { float p = ins->first[k], q = ins->second[k], s = (w1 * a * p + w2 * b * q + w0) / (w1 * p * p + w2 * q * q + w0), \
                     x1 = a - s * p, x2 = b - s * q, x0 = s - 1; e = w1 * x1 * x1 + w2 * x2 * x2 + w0 * x0 * x0; }
    for (int step = 8, from = 0, to = n - 1; step; step = step == 8 ? 1 : 0) {            /* every eighth size, then all around the best */
        for (int k = from; k <= to; k += step) { float e; MISS(k, e) if (e < low) low = e, i = k; }
        from = i > 7 ? i - 7 : 0; to = i + 7 < n ? i + 7 : n - 1;
    }
    *best = i; *um = ins->um[i];
    if (i > 0 && i < n - 1) {                                                             /* between the stored sizes */
        MISS(i - 1, miss[0]) MISS(i + 1, miss[2])
        float p = miss[0], q = miss[2], d = p - 2 * low + q, x = d > 0 ? 0.5f * (p - q) / d : 0;
        *um += x * (x > 0 ? ins->um[i + 1] - *um : *um - ins->um[i - 1]); low -= 0.25f * (p - q) * x;
    }
#undef MISS
    return low > 0 ? low : 0;
}

static float optical_from_violet(const instrument *ins, float l)
{
    int a = 0, b = ins->steps - 1;
    if (l <= ins->small_log[0]) return ins->small_um[0];
    if (l >= ins->small_log[b]) return ins->small_um[b];
    while (b - a > 1) { int m = (a + b) / 2; if (ins->small_log[m] <= l) a = m; else b = m; }
    return ins->small_um[a] + (ins->small_um[b] - ins->small_um[a]) * (l - ins->small_log[a]) / (ins->small_log[b] - ins->small_log[a]);
}

/* Average of all sizes and materials that could give these heights, each weighted by how well it fits. optical_um uses
   brightness alone. Many sizes above 2 um look alike, so um also asks which of them fits the flight time.

   The misfit is added up in whole numbers (4096 = 1), two signals at once, and given up as soon as it is too large to
   matter. Whole sizes are skipped with the smallest and largest brightness of all materials. Nothing that counts is lost. */
static void size_from_all(const stretch *st, const instrument *ins, particle *p)
{
    enum { ONE = 4096, MATTERS = 16 * ONE, PAIRS = MAX_SIGNALS / 2 };
    static struct { uint32_t miss; int size; } kept[2048];
    struct { uint32_t obs, both_ways; int32_t trust[2]; int at; } pair[PAIRS]; int used = 0, many = 0;
    for (int s = 0; s < ins->signals; s += 2) {
        pair[used].obs = pair[used].both_ways = 0; pair[used].at = s;
        for (int k = 0; k < 2; k++) {
            int c = ins->fit_signal[s + k][1]; float h = p->height[ins->fit_signal[s + k][0]][c], e = 1.2f * st->noise[c], a = fabsf(h) > e ? fabsf(h) : e;
            pair[used].trust[k] = 0;
            if (h == 0) continue;
            int32_t o = (int32_t)(1000 * quick_log(a) + 3000.5f); o = o < 0 ? 0 : o > 0x7fff ? 0x7fff : o;
            pair[used].obs |= (uint32_t)o << 16 * k; if (h > 0) pair[used].both_ways |= 0xffffu << 16 * k;       /* at its limit: at least this bright */
            pair[used].trust[k] = (int32_t)(2 * 64 * 32.768f / sqrtf(TRUST * TRUST + (e / a) * (e / a)));
        }
        if (pair[used].trust[0] || pair[used].trust[1]) used++;
    }
    const int sizes = ins->fit_sizes, materials = ins->materials, signals = ins->signals; const float *lu = ins->fit_log_um;
    const bool timed = p->flight_um > 0.6f;
    const float sure = timed ? ONE * 4 / (DENSITY_SPREAD * DENSITY_SPREAD) : 0, middle = timed ? quick_log(p->flight_um / DENSITY_ROOT) : 0;
    uint32_t low[2] = { 1u << 30, 1u << 30 };
    int guess = (int)(((timed ? middle : quick_log(p->um)) - lu[0]) / (lu[1] - lu[0]) + 0.5f);
    guess = guess < 0 ? 0 : guess > sizes - 1 ? sizes - 1 : guess;
/* add the misfit of pair q; d: how far the two signals are off */
#define ADD(d) { uint32_t d2 = d; int32_t a = part_low(pair[q].trust[0], d2), b = part_high(pair[q].trust[1], d2); sum += (uint32_t)(a * a) + (uint32_t)(b * b); }
    for (int k = -1; k < sizes; k++) {                                                  /* the likeliest size first */
        int i = k < 0 ? guess : k; if (k == guess) continue;
        uint32_t cut = low[0] + MATTERS, extra = 0, sum = 0;
        if (timed) { float away = lu[i] - middle; extra = (uint32_t)(sure * away * away); if (low[1] + MATTERS > extra + cut) cut = low[1] + MATTERS - extra; }
        const int16_t *least = ins->fit_range[i][0], *most = ins->fit_range[i][1];
        for (int q = 0; q < used && sum <= cut; q++) ADD(above2(pair[q].obs, (uint32_t)two(most + pair[q].at)) | (above2((uint32_t)two(least + pair[q].at), pair[q].obs) & pair[q].both_ways))
        if (sum > cut) continue;
        const int16_t *m = ins->fit + i * materials * signals;
        for (int j = 0; j < materials; j++, m += signals) {
            sum = 0;
            for (int q = 0; q < used && sum <= cut; q++) { uint32_t w = (uint32_t)two(m + pair[q].at), o = pair[q].obs; ADD(above2(o, w) | (above2(w, o) & pair[q].both_ways)) }
            if (sum > cut || many == (int)(sizeof kept / sizeof kept[0])) continue;
            kept[many].miss = sum; kept[many++].size = i;
            if (sum < low[0]) low[0] = sum;
            if (sum + extra < low[1]) low[1] = sum + extra;
        }
    }
#undef ADD
    float sum[2] = {0}, top[2] = {0};
    for (int k = 0; k < many; k++) {
        float l = lu[kept[k].size]; uint32_t miss = kept[k].miss;
        if (miss - low[0] < MATTERS) { float w = quick_exp((miss - low[0]) * (-0.5f / ONE)); sum[0] += w; top[0] += w * l; }
        if (!timed) continue;
        float away = l - middle; miss += (uint32_t)(sure * away * away);
        if (miss - low[1] < MATTERS) { float w = quick_exp((miss - low[1]) * (-0.5f / ONE)); sum[1] += w; top[1] += w * l; }
    }
    p->um = p->optical_um = quick_exp(top[0] / sum[0]); p->misfit = low[0] * (1.0f / ONE);
    if (timed) p->um = quick_exp(top[1] / sum[1]);
}

/* Samples of one sensor from the ring, less the steady light. Returns whether the sensor hit its limit. */
static bool take(const finder *f, const stretch *st, int sensor, int from, int count, float *out)
{
    const int16_t *past = f->past[sensor]; unsigned at = (unsigned)st->from + (unsigned)from; const float base = st->base[sensor]; int most = 0;
    for (int i = 0; i < count; i++) { int v = past[at++ & (HISTORY - 1)]; if (v > most) most = v; out[i] = v - base; }
    return most >= f->ins->limit;
}

static void look(finder *f, const stretch *st, bool hurry)
{
    static float ring_[MAX_GROUP + 4], side[MAX_GROUP]; float *const ring = ring_ + 2;
    static flash violet[MAX_FLASHES + 8], angle[MAX_FLASHES]; static candidate cand[MAX_FLASHES + 8];
    const instrument *ins = f->ins; const int n = st->n; int nv = 0, na = 0, which = 0;

    /* violet flashes. Where the sensor is at its limit nothing else can be seen, and the angle sensors have to give the time */
    float mid[8]; const float limit = ins->limit - st->base[VIOLET];
    if (take(f, st, VIOLET, 0, n, y)) for (int i = 0; i < n && nv < 8; i++) if (y[i] >= limit) {
        int j = i; while (j < n && y[j] >= limit) j++;
        int end = j + 7; while (end < n && y[end] > 2 * st->noise[VIOLET] && y[end] <= y[end - 1]) end++;      /* until it has settled */
        mid[nv++] = 0.5f * (i + j - 1);
        for (int q = i > 4 ? i - 4 : 0; q < end && q < n; q++) y[q] = 0;
        i = end;
    }
    int more = flashes(ins, 1, 0, n, st->noise[VIOLET], st->found_noise, violet + nv);
    if (nv + more > MAX_FLASHES) more = MAX_FLASHES - nv;
    const int total = nv + more; int lo = n, hi = 0;
    for (int i = 0; i < total; i++) {                                                     /* where their green and red flashes can be */
        float t = i < nv ? mid[i] : violet[i].t; int room = f->room[i < nv || violet[i].height > f->dim];
        if (t - room < lo) lo = (int)(t - room);
        if (t + 6 > hi) hi = (int)(t + 6);
    }
    if (lo < 0) lo = 0;
    if (hi > n) hi = n;

    if (hi - lo > SPAN) {
        /* the sensors that give the time, added up. The ring is first made exactly as fast as the 45 degree sensor */
        const int wide = hi - lo; bool full = take(f, st, RING, lo, wide, ring), full45 = take(f, st, SIDE45, lo, wide, side);
        which = full ? (full45 ? 2 : 1) : 0; const float *m = ins->mix[which], *e = ins->even;
        if (which == 0) {
            float a = ring[0], b = a, c = a, d = ring[1]; ring[wide] = ring[wide + 1] = ring[wide - 1];
            for (int i = 0; i < wide; i++) { float g = ring[i + 2]; y[lo + i] = m[RING] * (e[0] * a + e[1] * b + e[2] * c + e[3] * d + e[4] * g) + m[SIDE45] * side[i]; a = b; b = c; c = d; d = g; }
        } else if (which == 1) for (int i = 0; i < wide; i++) y[lo + i] = m[SIDE45] * side[i];
        else {
            memset(y + lo, 0, (size_t)wide * sizeof *y);
            for (int s = SIDE90; s <= TILTED; s++) { take(f, st, s, lo, wide, side); for (int i = 0; i < wide; i++) y[lo + i] += m[s] * side[i]; }
        }
        float mn = st->mixed_noise[which];
        na = flashes(ins, which == 2 ? 2 : 0, lo, hi, mn, mn * st->found_noise / st->noise[VIOLET], angle);
    }
    for (int i = 0; i < nv; i++) {
        int k = -1; for (int a = 0; a < na; a++) if (fabsf(angle[a].t - mid[i]) < 1.5f && (k < 0 || angle[a].height > angle[k].height)) k = a;
        if (k >= 0) violet[i] = angle[k];
        else violet[i] = (flash){ .t = mid[i], .error = 0.3f, .snr = 1000, .width = ins->usual[1] };
        violet[i].height = limit; violet[i].log_height = quick_log(limit);
    }

    const float size1 = 0.98f * ins->first[0], size2 = 0.98f * ins->second[0];
    const float far1 = 1.02f * ins->first[ins->sizes - 1], far2 = 1.02f * ins->second[ins->sizes - 1];
    for (int i = 0; i < total; i++) {
        candidate *c = &cand[i]; *c = (candidate){ .violet = violet[i], .clipped = i < nv, .fit = 1e9f, .second_best = 1e9f, .g = -1, .r = -1 };
        const flash *v = &c->violet; c->optical_um = optical_from_violet(ins, v->log_height);
        for (int r = 0; r < na; r++) {
            float b = (v->t - angle[r].t) * f->speed; if (b < size2 || b > far2) continue;
            for (int g = 0; g < r; g++) {
                float a = (angle[r].t - angle[g].t) * f->speed, um; int k; if (a < size1 || a > far1) continue;
                float e = flight_size(ins, f->speed, &angle[g], &angle[r], v, &k, &um);
                if (e > BAD_FIT) continue;
                if (which == 0) {
                    float dg = angle[g].log_height - ins->bright[k][0], dr = angle[r].log_height - ins->bright[k][1];
                    if (fabsf(dg) > ROUGHLY || fabsf(dr) > ROUGHLY || fabsf(dg - dr) > ROUGHLY) continue;
                }
                if (e < c->fit) c->second_best = c->fit, c->fit = e, c->flight_um = um, c->g = g, c->r = r;
                else if (e < c->second_best) c->second_best = e;
            }
        }
    }
    const float reach = 0.8f * (ins->first[ins->sizes - 1] + ins->second[ins->sizes - 1]);
    const float begin = (int)(st->count_from - st->from) - 0.5f, end = (int)(st->count_to - st->from) - 0.5f;
    for (int i = 0; i < total; i++) {
        candidate *c = &cand[i]; const flash *v = &c->violet; particle p; memset(&p, 0, sizeof p);
        if (v->t < begin || v->t >= end) continue;                                        /* belongs to the stretch before or after */
        p.time = (st->from << 8) + (uint64_t)(int)(v->t * 256); p.clipped = c->clipped;
        p.height[BLUE][VIOLET] = c->clipped ? -v->height : v->height;
        p.um = p.optical_um = c->optical_um; p.misfit = -1;
        if (c->g < 0) p.kind = p.optical_um > EXPECT_ALL ? DAMAGED : SMALL;
        else {
            bool twice = c->second_best < c->fit + 4;
            for (int j = 0; j < total; j++) if (j != i) {
                const candidate *o = &cand[j];
                if (o->g >= 0 ? o->g == c->g || o->r == c->r || o->g == c->r || o->r == c->g : fabsf(o->violet.t - v->t) < reach && o->optical_um > EXPECT_ALL) twice = true;
            }
            p.kind = twice ? UNCLEAR : FULL;
        }
        /* heights on every angle sensor. A small particle still gives a violet flash there, which tells materials apart */
        const flash *three[COLOURS] = { p.kind == FULL ? &angle[c->g] : NULL, p.kind == FULL ? &angle[c->r] : NULL, v };
        if (p.kind == FULL) {
            p.flight[0] = three[1]->t - three[0]->t; p.flight[1] = three[2]->t - three[1]->t;
            p.flight_um = c->flight_um;
        }
        for (int q = 0; q < COLOURS; q++) if (three[q]) {
            int at = (int)(three[q]->t + TAPS + 0.5f) - TAPS, w = (int)(three[q]->width + 0.5f), ph = (int)((three[q]->t - at + 0.5f) * PHASES);
            if (ph > PHASES - 1) ph = PHASES - 1;
            for (int s = 0; s < VIOLET; s++) {
                float near[TAPS], a; bool stop = take(f, st, s, at - TAPS / 2, TAPS, near);
                if (stop) a = -(ins->limit - st->base[s]), p.clipped = true;
                else {
                    a = dot7(ins->pulse[s > SIDE45 ? 2 : 0].project[w][ph], near);
                    if (a < 0.5f * st->noise[s]) a = 0.5f * st->noise[s];
                }
                p.height[q][s] = a;
            }
        }
        if (p.optical_um > FIT_FROM) { if (hurry) p.rough = true; else size_from_all(st, ins, &p); }
        if (p.um < EXPECT_ALL) p.flight_um = 0;                                           /* small particles keep up with the air */
        if (__atomic_load_n(&f->newest, __ATOMIC_ACQUIRE) - (uint32_t)st->from > HISTORY - LATEST) { f->late++; return; }     /* overwritten meanwhile */
        f->tell(&p, f->user);
    }
}

bool finder_look(finder *f)
{
    uint32_t got = f->got; if (got == __atomic_load_n(&f->put, __ATOMIC_ACQUIRE)) return false;
    stretch st = f->waiting[got % WAITING];
    __atomic_store_n(&f->got, got + 1, __ATOMIC_RELEASE);
    look(f, &st, __atomic_load_n(&f->newest, __ATOMIC_ACQUIRE) - (uint32_t)st.from > HURRY);
    return true;
}
