/* See scatter.h. The steps:
 *
 *  1. Every sample: a short filter shaped like a signal runs over the violet sensor. A peak above 6.3 times the noise
 *     opens a stretch of samples, long enough before and after for the slowest particle. The steady light and the noise
 *     are followed between the signals.
 *  2. When a stretch is complete, take the largest signal first, subtract its shape, and look again. Next to a much
 *     larger signal a second one must also exceed 2 % of it, and just after it 0.4 %, because real amplifiers settle slowly.
 *  3. For each violet signal, try every pair of earlier signals as its green and red ones. Both flight times must fit one
 *     size at the present air speed, and the brightness must fit that size roughly.
 *  4. A signal belongs to one particle only. If two particles want the same one, or two choices fit about equally well,
 *     no flight time is reported. The same if a bright particle without a partner is close enough for a swap.
 *
 * finder_search does step 1 in an interrupt, finder_look the rest in the main loop. At 800 MHz there are 267 clock cycles for
 * each sample. The slow loops are written twice: for the Cortex-M55, which works on four floats or eight samples at once,
 * and in plain C for a computer or a smaller processor. test_speed.py checks that both find the same particles.
 */
#include "scatter.h"

#include <math.h>
#include <string.h>

#if defined(__ARM_FEATURE_MVE) && __ARM_FEATURE_MVE == 3
#include <arm_mve.h>              /* Cortex-M55: works on four floats or eight samples at once */
#define WIDE 1
#elif defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

#define FIND_AT 6.3f              /* noise widths; one false count in about five minutes */
#define NEXT_TO 0.02f             /* a signal next to a larger one must exceed this share of it */
#define SOON_AFTER 0.004f         /* and this share for SETTLE samples after it */
#define SETTLE 16
#define SPEED_SPREAD 0.003f       /* air speed differs this much between particles */
#define GAP_ERROR 0.002f          /* spacing of the sheets, after calibration */
#define LEARN_ERROR 0.1f          /* and before it */
#define BAD_FIT 12.0f
#define EXPECT_ALL 0.45f          /* um: above this, a particle must show a green and a red signal */
#define DENSITY_ROOT 1.2247f      /* square root of 1.5, the usual density of outdoor particles */
#define DENSITY_SPREAD 0.25f      /* how much the logarithm of the density varies */
#define FIT_FROM 0.18f            /* um: below this the angle sensors see too little */
#define TRUST 0.15f               /* brightness is trusted to 15 %: the table is coarse and real particles are not perfect spheres */
#define ROUGHLY 2.7f              /* brightness may differ by a factor of 15 from that of an ordinary particle of the same flight time */
#define EDGE 6                    /* samples added to each end of a stretch */
#define APART 8                   /* a signal this soon after a stretch still belongs to it */
#define FOLLOW 2                  /* follow the noise every second time, so with one sample in 64 */
#define LEVEL 0.25f               /* the steady light swings with mains, pump and lasers. Its level and its slope are followed with */
#define SLOPE (1.0f / 32)         /* these shares of the difference between the average of STEP samples and what was expected */
#define AT_ONCE 16                /* the first steps, in which the level jumps to where it belongs */
#define PATIENCE 64               /* after so many steps without a quiet one, 0.7 ms, the steady light itself may have jumped: follow anyway */
#define QUIET 4096                /* samples used to learn the noise before anything is counted */
#define HURRY (HISTORY / 2)       /* a stretch that had to wait this long, 2.7 ms, is measured without the fit over all angles */
#define LATEST 256                /* samples the converter may be ahead of finder_search */

typedef struct { float t, height, error, snr, width, log_height; } peak;
typedef struct { peak violet; bool clipped; float fit, second_best, flight_um, optical_um; int g, r; } candidate;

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

#if WIDE

/* The filter over x[0] to x[6]; c holds its seven numbers and a zero. */
static inline int32_t filter(const int16_t *x, const int32_t *c) { return vmladavq_s16(vldrhq_s16(x), vldrhq_s16((const int16_t *)c)); }

/* Is the filter above `top` at any of the 32 places that start at x? */
static inline bool any_above(const int16_t *x, const int32_t *c, int32_t top)
{
    const int16x8_t k = vldrhq_s16((const int16_t *)c); int32_t sign = 0;
    for (int i = 0; i < STEP; i++) sign |= top - vmladavq_s16(vldrhq_s16(x + i), k);
    return sign < 0;
}

#else

static inline int32_t two(const int16_t *x) { int32_t v; memcpy(&v, x, sizeof v); return v; }

#if defined(__ARM_FEATURE_DSP)
static inline int32_t mac(int32_t a, int32_t b, int32_t sum) { return __smlad(a, b, sum); }
#else
static inline int32_t mac(int32_t a, int32_t b, int32_t sum) { return sum + (int16_t)a * (int16_t)b + (a >> 16) * (b >> 16); }
#endif

/* The filter over x[0] to x[6]. */
static inline int32_t filter(const int16_t *x, const int32_t *c) { return mac(two(x), c[0], mac(two(x + 2), c[1], mac(two(x + 4), c[2], x[6] * (int16_t)c[3]))); }

/* Is the filter above `top` at any of the eight places that start at x? */
static inline bool any_above_8(const int16_t *x, const int32_t *c, int32_t top)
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

static inline bool any_above(const int16_t *x, const int32_t *c, int32_t top)
{
    bool any = false; for (int i = 0; i < STEP; i += 8) any |= any_above_8(x + i, c, top);
    return any;
}

#endif

void finder_calibrate(finder *f, const float gap[2], const float gain[COLOURS][SENSORS], bool learn)
{
    const float longer = 1.02f * (gap[0] > gap[1] ? gap[0] : gap[1]), wide = learn ? 1 + 2 * LEARN_ERROR : longer > 1.03f ? longer : 1;
    for (int k = 0; k < 2; k++) f->gap[k] = gap[k];
    f->gap_error = learn ? LEARN_ERROR : GAP_ERROR;
    memcpy(f->gain, gain, sizeof f->gain);
    for (int c = 0; c < COLOURS; c++) f->log_gain[c] = quick_log(gain[c][c == BLUE ? VIOLET : SIDE45]);
    f->dim = f->dim_design * gain[BLUE][VIOLET];
    for (int k = 0; k < 3; k++) f->room[k] = EDGE + (int)((f->room_design[k] - EDGE) * wide * (learn && longer > 1 ? longer : 1) + 0.5f);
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
    f->room[0] = (int)(ins->first[i] + ins->second[i]) + EDGE; while (i < ins->sizes - 1 && ins->um[i] < 14.0f) i++;
    f->usual_flight = (int)(ins->first[i] + ins->second[i]); f->room[1] = f->usual_flight + EDGE;
    f->room[2] = (int)(ins->first[ins->sizes - 1] + ins->second[ins->sizes - 1]) + EDGE + SPAN;          /* its top is flat, and may be seen late */
    f->n = STEP + TAPS / 2;                                                           /* so that the filter reads whole words */
    int32_t k[TAPS + 2] = {0};
    for (i = 0; i < TAPS; i++) { k[i + 1] = lroundf(WHOLE * ins->find[i]); f->taps_sum += k[i + 1]; }
    f->huge = 0.8f * ins->limit * (f->taps_sum < WHOLE ? f->taps_sum / WHOLE : 1);
    for (i = 0; i < 4; i++) {
        f->taps[i] = (int32_t)((uint32_t)(k[2 * i + 1] & 0xffff) | (uint32_t)k[2 * i + 2] << 16);
        f->taps[i + 4] = (int32_t)((uint32_t)(k[2 * i] & 0xffff) | (uint32_t)k[2 * i + 1] << 16);
    }
    f->dim_design = f->dim; memcpy(f->room_design, f->room, sizeof f->room);
    float one[COLOURS][SENSORS]; for (i = 0; i < COLOURS * SENSORS; i++) one[i / SENSORS][i % SENSORS] = 1;
    finder_calibrate(f, (float[2]){1, 1}, one, false);
}

static void hand_over(finder *f, uint64_t until, uint64_t count_to)
{
    stretch *s = &f->now; uint32_t put = f->put;
    s->n = (int)(until - s->from); s->count_to = f->counted = count_to; s->found_noise = f->found_noise; f->open = false;
    const float back = (float)(int64_t)(f->n + STEP / 2 - s->from);
    for (int c = 0; c < SENSORS; c++) s->slope[c] = f->slope[c] * (1.0f / STEP), s->base[c] = f->base[c] - s->slope[c] * back;
    memcpy(s->noise, f->noise, sizeof s->noise); memcpy(s->mixed_noise, f->mixed_noise, sizeof s->mixed_noise);
    if (put - __atomic_load_n(&f->got, __ATOMIC_ACQUIRE) >= WAITING) { f->missed++; return; }
    f->waiting[put % WAITING] = *s;
    __atomic_store_n(&f->put, put + 1, __ATOMIC_RELEASE);
}

/* A violet signal at sample p. A dim one comes from a particle too small to lag behind the air, so its other two signals
   are close by. A bright one needs more room: before it for its own signals, after it for those of a slower neighbour. */
static void saw(finder *f, uint64_t p, float height)
{
    const bool bright = height > f->dim; const unsigned back = (unsigned)f->room[height > f->huge ? 2 : bright];
    uint64_t from = p > back ? p - back : 0, until = p + 4 + (bright ? (unsigned)f->room[1] : EDGE);
    if (f->open) {
        if (from > f->now.from) from = f->now.from;
        if (until < f->until) until = f->until;
        if (until - from > MAX_GROUP) { hand_over(f, f->until, p); f->crowded++; from = p > back ? p - back : 0; }
    }
    if (!f->open) { f->open = true; f->now.count_from = from > f->counted ? from : f->counted; }
    f->now.from = from; f->until = until;
}

/* Average of STEP samples from place `at` of the ring. */
static inline float average(const int16_t *past, unsigned at)
{
    int32_t sum = 0;
#if WIDE
    if (at + STEP <= HISTORY) { for (int i = 0; i < STEP; i += 8) sum = vaddvaq_s16(sum, vldrhq_s16(past + at + i)); return sum * (1.0f / STEP); }
#endif
    for (unsigned i = 0; i < STEP; i++) sum += past[(at + i) & (HISTORY - 1)];
    return sum * (1.0f / STEP);
}

/* Smallest of STEP samples. Signals of particles only go up, so this stays right while they pass. */
static int32_t lowest(const int16_t *past, unsigned at)
{
    int32_t low = 32767; for (unsigned i = 0; i < STEP; i++) { const int32_t x = past[(at + i) & (HISTORY - 1)]; if (x < low) low = x; }
    return low;
}

/* Follow the steady light with the average of the present STEP samples. While particles pass, it goes on as it did before. */
static void follow_level(finder *f)
{
    const bool start = f->blocks < AT_ONCE; if (start) f->blocks++;
    const unsigned at = (unsigned)f->n & (HISTORY - 1);
    const bool all = start || f->busy >= PATIENCE || f->n / STEP % 2 == 0;                /* the plain sensors find nothing on their own: every second time will do */
    for (int c = all ? 0 : VIOLET; c < SENSORS; c++) {
        const float lim = 3 * f->noise[c];
        if (f->busy >= PATIENCE) { f->base[c] = lowest(f->past[c], at) + 2 * f->noise[c]; f->slope[c] = 0; continue; }     /* the least of 32 is two noise widths low */
        const float e = average(f->past[c], at) - f->base[c];
        if (start) f->base[c] += e;
        else if (e > lim || e < -lim) f->base[c] += e > 0 ? LEVEL * lim : -LEVEL * lim;                                   /* a jump, not a swing: leave the slope */
        else f->base[c] += LEVEL * e, f->slope[c] += (c == VIOLET ? SLOPE : SLOPE / 2) * e;
    }
}

/* Follow the noise with one sample. */
static void follow_noise(finder *f, float a)
{
    const instrument *ins = f->ins; float d[SENSORS];
    if (f->updates < 2048) f->updates++;
    float slow = f->updates < 32 ? 1.0f / 16 : 1.0f / (f->updates - 16);
    float z = fabsf(a), lim = 3 * f->found_noise; if (z > lim) z = lim;
    f->found_noise += slow * (1.2545f * z - f->found_noise);
    for (int c = 0; c < SENSORS; c++) {
        float x = f->past[c][f->n & (HISTORY - 1)] - f->base[c]; lim = 3 * f->noise[c];
        x = x > lim ? lim : x < -lim ? -lim : x; d[c] = x;
        f->noise[c] += slow * (1.2545f * fabsf(x) - f->noise[c]);
    }
    for (int m = 0; m < TIMERS; m++) {
        float s = 0; for (int c = 0; c < VIOLET; c++) s += ins->mix[m][c] * d[c];
        f->mixed_noise[m] += slow * (1.2533f * fabsf(s) - f->mixed_noise[m]);
    }
}

void finder_search(finder *f, uint64_t taken)
{
    enum { BEFORE = TAPS / 2 + 1, SEEN = BEFORE + STEP + TAPS / 2 + 2 };               /* samples read around STEP places; the last one counts nothing */
    int16_t joined[SEEN];
    while (taken >= f->n + STEP + BEFORE) {
        unsigned at = (unsigned)(f->n - BEFORE) & (HISTORY - 1); const int16_t *x = &f->past[VIOLET][at];
        if (at + SEEN > HISTORY) {                                                      /* the end of the ring lies in between */
            for (int i = 0; i < SEEN; i++) joined[i] = f->past[VIOLET][(at + i) & (HISTORY - 1)];
            x = joined;
        }
        float level = f->taps_sum * f->base[VIOLET]; int32_t top = (int32_t)(level + WHOLE * FIND_AT * f->found_noise);
        const bool any = f->n > QUIET && any_above(x + 1, f->taps, top);
        if (any) for (int j = 0; j < STEP; j++) {
            int32_t a = filter(x + 1 + j, f->taps);
            if (f->open && f->n + j > f->until + APART) hand_over(f, f->until, f->until);
            if (a > top && a >= filter(x + j, f->taps) && a > filter(x + 2 + j, f->taps)) saw(f, f->n + j, (a - level) * (1 / WHOLE));
        }
        const bool quiet = !any && !f->open; f->busy = quiet ? 0 : f->busy + 1;
        if (quiet && f->blocks >= AT_ONCE && f->n / STEP % FOLLOW == 0) follow_noise(f, (filter(x + 1, f->taps) - level) * (1 / WHOLE));
        if (quiet || f->busy >= PATIENCE) follow_level(f);
        for (int c = 0; c < SENSORS; c++) f->base[c] += f->slope[c];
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
static float y_[MAX_GROUP + 2 * PAD], score_[MAX_GROUP + 2 * PAD], floor_[MAX_GROUP + 4];
static float *const y = y_ + PAD, *const score = score_ + PAD;

/* The loops that take the time. Each may write or read up to three places more than asked for: all arrays have room for it.
   The two versions give the same result apart from rounding. */
#if WIDE

static inline float sum4(float32x4_t v) { return vgetq_lane_f32(v, 0) + vgetq_lane_f32(v, 1) + vgetq_lane_f32(v, 2) + vgetq_lane_f32(v, 3); }

static inline float dot8(const float *a, const float *b) { return sum4(vfmaq_f32(vmulq_f32(vldrwq_f32(a), vldrwq_f32(b)), vldrwq_f32(a + 4), vldrwq_f32(b + 4))); }

static inline void fill(float *out, float v, int n) { const float32x4_t x = vdupq_n_f32(v); for (int i = 0; i < n; i += 4) vstrwq_f32(out + i, x); }

/* out += k x */
static inline void add(float *out, const float *x, float k, int n) { for (int i = 0; i < n; i += 4) vstrwq_f32(out + i, vfmaq_n_f32(vldrwq_f32(out + i), vldrwq_f32(x + i), k)); }

/* out[i] = sum of c[k] x[i + k] */
static inline void slide(float *out, const float *x, const float *c, int taps, int n)
{
    for (int i = 0; i < n; i += 4) {
        float32x4_t v = vmulq_n_f32(vldrwq_f32(x + i), c[0]);
        for (int k = 1; k < taps; k++) v = vfmaq_n_f32(v, vldrwq_f32(x + i + k), c[k]);
        vstrwq_f32(out + i, v);
    }
}

/* Converter steps to floats, less the steady light: base at the first one, and its change from one to the next. Returns the largest. */
static inline int32_t floats(float *out, const int16_t *x, float base, float slope, int n)
{
    int32x4_t most = vdupq_n_s32(0); const float at[4] = { base, base + slope, base + 2 * slope, base + 3 * slope }; float32x4_t level = vldrwq_f32(at);
    for (int i = 0; i < n; i += 4) {
        mve_pred16_t p = vctp32q((uint32_t)(n - i)); int32x4_t v = vldrhq_z_s32(x + i, p);
        most = vmaxq_s32(most, v); vstrwq_f32(out + i, vsubq_f32(vcvtq_f32_s32(v), level)); level = vaddq_n_f32(level, 4 * slope);
    }
    return vmaxvq_s32(0, most);
}

/* Place of the largest peak in score[from..to) that is above `top` and above its floor, or -1. */
static inline int highest(int from, int to, float *top)
{
    int at = -1; float t = *top;
    for (int i = from; i < to; i += 4) {
        const float32x4_t a = vldrwq_f32(&score[i]); mve_pred16_t p = vcmpgtq_m_n_f32(a, t, vctp32q((uint32_t)(to - i)));
        if (!p) continue;
        p = vcmpgtq_m_f32(a, vldrwq_f32(&floor_[i]), p); p = vcmpgeq_m_f32(a, vldrwq_f32(&score[i - 1]), p); p = vcmpgtq_m_f32(a, vldrwq_f32(&score[i + 1]), p);
        for (int k = 0; p; k++, p >>= 4) if (p & 1 && score[i + k] > t) t = score[i + k], at = i + k;
    }
    *top = t; return at;
}

/* How well a signal of each phase explains the samples v: height^2 x weight. n is a multiple of four. */
static inline void suit(float *out, const float (*project)[PHASES], const float *weight, const float *v, int first, int n)
{
    for (int p = first; p < first + n; p += 4) {
        float32x4_t a = vmulq_n_f32(vldrwq_f32(&project[0][p]), v[0]);
        for (int k = 1; k < TAPS; k++) a = vfmaq_n_f32(a, vldrwq_f32(&project[k][p]), v[k]);
        a = vmaxnmq_f32(a, vdupq_n_f32(0)); vstrwq_f32(&out[p], vmulq_f32(vmulq_f32(a, a), vldrwq_f32(&weight[p])));
    }
}

#else

static inline float dot8(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6] + a[7] * b[7];
}

static inline void fill(float *out, float v, int n) { for (int i = 0; i < n; i++) out[i] = v; }

/* out += k x */
static inline void add(float *out, const float *x, float k, int n) { for (int i = 0; i < n; i++) out[i] += k * x[i]; }

/* out[i] = sum of c[k] x[i + k] */
static inline void slide(float *out, const float *x, const float *c, int taps, int n)
{
    for (int i = 0; i < n; i++) { float v = 0; for (int k = 0; k < taps; k++) v += c[k] * x[i + k]; out[i] = v; }
}

/* Converter steps to floats, less the steady light: base at the first one, and its change from one to the next. Returns the largest. */
static inline int32_t floats(float *out, const int16_t *x, float base, float slope, int n)
{
    int32_t most = 0; for (int i = 0; i < n; i++) { if (x[i] > most) most = x[i]; out[i] = x[i] - (base + slope * i); }
    return most;
}

/* Place of the largest peak in score[from..to) that is above `top` and above its floor, or -1. */
static inline int highest(int from, int to, float *top)
{
    int at = -1; float t = *top;
    for (int i = from; i < to; i++) { float a = score[i]; if (a > t && a > floor_[i] && a >= score[i - 1] && a > score[i + 1]) t = a, at = i; }
    *top = t; return at;
}

/* How well a signal of each phase explains the samples v: height^2 x weight. n is a multiple of four. */
static inline void suit(float *out, const float (*project)[PHASES], const float *weight, const float *v, int first, int n)
{
    for (int p = first; p < first + n; p++) { float a = 0; for (int k = 0; k < TAPS; k++) a += project[k][p] * v[k]; out[p] = a > 0 ? a * a * weight[p] : 0; }
}

#endif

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

/* Height, time and width of a bright signal, better than the stored steps: least squares, three rounds. */
static void refine(const instrument *ins, int kind, int lo, int hi, peak *f)
{
    enum { CUT = (SPAN - TAPS) / 2 };
    int i = (int)(f->t + PAD + 0.5f) - PAD;
    if (i - TAPS / 2 < lo || i + TAPS / 2 >= hi) return;
    for (int round = 0; round < 3; round++) {
        float d[4][TAPS + 1], e[3][TAPS + 1], m[3][4]; between s = shapes_near(ins, kind, f->width, f->t);
        const float *v = &y[s.i - TAPS / 2], h = f->height, hp = h * PHASES;
        const float *a = s.a + CUT, *b = s.b + CUT, *c = s.c + CUT, *g = s.d + CUT; const float keep = 1 - s.share, turn = 1 - s.part;
#if WIDE
        for (int k = 0; k <= TAPS; k += 4) {                                            /* shape, and how it changes with time and width */
            const float32x4_t A = vldrwq_f32(a + k), B = vldrwq_f32(b + k), C = vldrwq_f32(c + k), G = vldrwq_f32(g + k);
            const float32x4_t ab = vfmaq_n_f32(vmulq_n_f32(A, turn), B, s.part), cg = vfmaq_n_f32(vmulq_n_f32(C, turn), G, s.part), now = vfmaq_n_f32(vmulq_n_f32(ab, keep), cg, s.share);
            vstrwq_f32(&d[0][k], now); vstrwq_f32(&d[1][k], vfmaq_n_f32(vmulq_n_f32(vsubq_f32(B, A), hp * keep), vsubq_f32(G, C), hp * s.share));
            vstrwq_f32(&d[2][k], vmulq_n_f32(vsubq_f32(cg, ab), h)); vstrwq_f32(&d[3][k], vfmaq_n_f32(vldrwq_f32(v + k), now, -h));
        }
#else
        for (int k = 0; k <= TAPS; k++) {
            const float ab = turn * a[k] + s.part * b[k], cg = turn * c[k] + s.part * g[k], now = keep * ab + s.share * cg;
            d[0][k] = now; d[1][k] = hp * (keep * (b[k] - a[k]) + s.share * (g[k] - c[k])); d[2][k] = h * (cg - ab); d[3][k] = v[k] - h * now;
        }
#endif
        for (int q = 0; q < 3; q++) {                                                   /* `unlike` is the same with rows and columns swapped */
            fill(e[q], 0, TAPS + 1);
            for (int k = 0; k < TAPS; k++) add(e[q], ins->unlike[k], d[q][k], TAPS + 1);
            for (int r = q; r < 4; r++) m[q][r] = dot8(e[q], d[r]);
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

/* Height and time of a signal near sample i. */
static void measure(const instrument *ins, int kind, int lo, int hi, int i, bool bright, float noise, peak *out)
{
    const int usual = ins->usual[kind]; int bw = usual, bp = 0; float best = -1, s[WIDTHS][PHASES]; const float *v = &y[i - TAPS / 2];
    suit(s[usual], ins->pulse[kind].project[usual], ins->pulse[kind].weight[usual], v, 0, PHASES);
    for (int p = 0; p < PHASES; p++) if (s[usual][p] > best) best = s[usual][p], bp = p;
    if (bright) {                                                                     /* other widths, at about the same time */
        const int first = bp > 0 ? bp - 1 : 0, last = bp < PHASES - 1 ? bp + 1 : bp, from = first < PHASES - 4 ? first : PHASES - 4;
        for (int w = 0; w < WIDTHS; w++) if (w != usual) {
            suit(s[w], ins->pulse[kind].project[w], ins->pulse[kind].weight[w], v, from, 4);
            for (int p = first; p <= last; p++) if (s[w][p] > best) best = s[w][p], bw = w, bp = p;
        }
    }
    float step = 0;
    if (!bright && bp > 0 && bp < PHASES - 1) {
        float a = s[bw][bp - 1], b = s[bw][bp], c = s[bw][bp + 1], d = a - 2 * b + c;
        if (d < 0) step = 0.5f * (a - c) / d;
    }
    out->t = i + (bp + step + 0.5f) * (1.0f / PHASES) - 0.5f;
    out->width = bw;
    out->height = sqrtf(best / ins->pulse[kind].weight[bw][bp]);
    out->snr = sqrtf(best) / noise;
    if (bright) {                                                                     /* next to another signal the fit can run away */
        const peak plain = *out; refine(ins, kind, lo, hi, out);
        if (!(out->height > 0.5f * plain.height && out->height < 2 * plain.height)) *out = plain;
    }
}

/* All signals in y[lo..hi), largest first, then sorted by time. */
static int peaks(const instrument *ins, int kind, int lo, int hi, float noise, float found_noise, peak *out)
{
    enum { NEAR = SPAN / 2 + TAPS / 2 + 1 };
    int count = 0, first = lo, last = hi - 1; const float least = FIND_AT * found_noise;
    fill(floor_ + lo, least, hi - lo);
    memset(y + lo - PAD, 0, PAD * sizeof *y); memset(y + hi, 0, PAD * sizeof *y);
    while (count < MAX_PEAKS) {
        slide(&score[first], &y[first - TAPS / 2], ins->find, TAPS, last - first + 1);
        float top = least; const int at = highest(lo + 1, hi - 1, &top);
        if (at < 0) break;
        peak *f = &out[count];
        measure(ins, kind, lo, hi, at, top > 30 * found_noise, noise, f);
        if (!(f->height > 0)) break;
        f->error = f->snr > 217 ? 0.006f : 1.3f / f->snr;                              /* samples */
        f->log_height = quick_log(f->height);
        between s = shapes_near(ins, kind, f->width, f->t); const float h = f->height, wa = h * s.wa, wb = h * s.wb, wc = h * s.wc, wd = h * s.wd;
        const int spare = f->width < 5 ? 8 : 0, left = s.i - SPAN / 2;                      /* a short signal is zero at both ends of what is stored */
        const int from = left + spare < lo ? lo - left : spare, until = left + SPAN - spare > hi ? hi - left : SPAN - spare;
#if WIDE
        for (int k = from; k < until; k += 4) {
            const mve_pred16_t p = vctp32q((uint32_t)(until - k)); float32x4_t a = vldrwq_f32(&y[left + k]);
            a = vfmsq_f32(a, vldrwq_z_f32(s.a + k, p), vdupq_n_f32(wa)); a = vfmsq_f32(a, vldrwq_z_f32(s.b + k, p), vdupq_n_f32(wb));
            a = vfmsq_f32(a, vldrwq_z_f32(s.c + k, p), vdupq_n_f32(wc)); a = vfmsq_f32(a, vldrwq_z_f32(s.d + k, p), vdupq_n_f32(wd));
            vstrwq_p_f32(&y[left + k], a, p);
        }
#else
        for (int k = from; k < until; k++) y[left + k] -= wa * s.a[k] + wb * s.b[k] + wc * s.c[k] + wd * s.d[k];
#endif
        /* a second signal close to this one has to be clearly brighter than what the subtraction can leave behind */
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
    for (int i = 1; i < count; i++) { peak f = out[i]; int j = i; while (j > 0 && out[j - 1].t > f.t) out[j] = out[j - 1], j--; out[j] = f; }
    return count;
}

/* Size that fits both flight times best, with the air speed free within its spread. Returns the misfit. */
static float flight_size(const finder *f, const peak *g, const peak *r, const peak *v, int *best, float *um)
{
    const instrument *ins = f->ins; const float even = f->gap_error;
    float a = (r->t - g->t) * f->speed / f->gap[0], b = (v->t - r->t) * f->speed / f->gap[1], low = 1e9f, miss[3] = {0}; int i = 0; const int n = ins->sizes;
    const float w1 = 1 / (g->error * g->error + r->error * r->error + even * even * a * a);
    const float w2 = 1 / (r->error * r->error + v->error * v->error + even * even * b * b), w0 = 1 / (SPEED_SPREAD * SPEED_SPREAD);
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

/* What was seen, for the fit over all sizes and materials. Unused signals have trust 0. */
typedef struct { int16_t seen[MAX_SIGNALS], most[MAX_SIGNALS], trust[MAX_SIGNALS]; } sight;

/* misfits: how badly each of n materials fits, in whole numbers (4096 = 1); w: their logs of brightness. A sensor at its limit has seen
   at least this much, so there w is cut down to what was seen. within: the same for the nearest brightness between least and most. */
#if WIDE
static void misfits(const sight *g, const int16_t *w, int n, uint32_t *out)
{
    const int16x8_t s0 = vldrhq_s16(g->seen), s1 = vldrhq_s16(g->seen + 8), m0 = vldrhq_s16(g->most), m1 = vldrhq_s16(g->most + 8);
    const int16x8_t t0 = vldrhq_s16(g->trust), t1 = vldrhq_s16(g->trust + 8);
    for (int j = 0; j < n; j++, w += MAX_SIGNALS) {
        int16x8_t a = vmulhq_s16(vabdq_s16(vminq_s16(vldrhq_s16(w), m0), s0), t0); int32_t sum = vmladavq_s16(a, a);
        a = vmulhq_s16(vabdq_s16(vminq_s16(vldrhq_s16(w + 8), m1), s1), t1); out[j] = (uint32_t)vmladavaq_s16(sum, a, a);
    }
}
static uint32_t within(const sight *g, const int16_t *least, const int16_t *most)
{
    int32_t sum = 0;
    for (int k = 0; k < MAX_SIGNALS; k += 8) {
        const int16x8_t s = vldrhq_s16(g->seen + k), w = vminq_s16(vmaxq_s16(s, vldrhq_s16(least + k)), vldrhq_s16(most + k));
        const int16x8_t a = vmulhq_s16(vabdq_s16(vminq_s16(w, vldrhq_s16(g->most + k)), s), vldrhq_s16(g->trust + k)); sum = vmladavaq_s16(sum, a, a);
    }
    return (uint32_t)sum;
}
#else
static inline uint32_t miss(const sight *g, int k, int w)
{
    const int o = g->seen[k], v = w < g->most[k] ? w : g->most[k], a = (o > v ? o - v : v - o) * g->trust[k] >> 16;
    return (uint32_t)(a * a);
}
static void misfits(const sight *g, const int16_t *w, int n, uint32_t *out)
{
    for (int j = 0; j < n; j++, w += MAX_SIGNALS) { uint32_t sum = 0; for (int k = 0; k < MAX_SIGNALS; k++) sum += miss(g, k, w[k]); out[j] = sum; }
}
static uint32_t within(const sight *g, const int16_t *least, const int16_t *most)
{
    uint32_t sum = 0; for (int k = 0; k < MAX_SIGNALS; k++) { int o = g->seen[k]; sum += miss(g, k, o < least[k] ? least[k] : o > most[k] ? most[k] : o); }
    return sum;
}
#endif

enum { ONE = 4096, MATTERS = 16 * ONE, MOST_KEPT = 2048, MOST_EASE = 100 };
static uint32_t kept_miss[MOST_KEPT + 4]; static float kept_log[MOST_KEPT + 4];           /* sizes and materials that fit well enough */

/* Average log of size, each kept one weighted by exp(-misfit / (2 ease)). `sure` x (log of size - middle)^2 is added to its misfit. */
static float weighted(int many, uint32_t low, float sure, float middle, float ease)
{
    const uint32_t reach = (uint32_t)(MATTERS * ease); const float fall = -0.5f / ONE / ease;
    for (int k = many; k < many + 4; k++) kept_miss[k] = low + reach, kept_log[k] = middle;
#if WIDE
    float32x4_t sum = vdupq_n_f32(0), top = sum;
    for (int k = 0; k < many; k += 4) {
        const float32x4_t l = vldrwq_f32(&kept_log[k]), away = vsubq_n_f32(l, middle);
        const uint32x4_t m = vsubq_n_u32(vaddq_u32(vldrwq_u32(&kept_miss[k]), vcvtq_u32_f32(vmulq_n_f32(vmulq_f32(away, away), sure))), low);
        const mve_pred16_t p = vcmphiq_u32(vdupq_n_u32(reach), m); if (!p) continue;
        float32x4_t x = vaddq_n_f32(vmulq_n_f32(vcvtq_f32_u32(m), fall * 1.44269504f), 127.0f); const int32x4_t e = vcvtq_s32_f32(x);       /* as in quick_exp */
        x = vsubq_f32(x, vcvtq_f32_s32(e)); float32x4_t w = vaddq_n_f32(vmulq_n_f32(x, 0.07908570f), 0.22451634f);
        w = vaddq_n_f32(vmulq_f32(w, x), 0.69639055f); w = vaddq_n_f32(vmulq_f32(w, x), 0.99989669f);
        w = vmulq_f32(w, vreinterpretq_f32_s32(vshlq_n_s32(e, 23)));
        sum = vaddq_m_f32(sum, sum, w, p); top = vfmaq_m_f32(top, w, l, p);
    }
    return sum4(top) / sum4(sum);
#else
    float sum = 0, top = 0;
    for (int k = 0; k < many; k++) {
        const float away = kept_log[k] - middle; const uint32_t m = kept_miss[k] + (uint32_t)(sure * away * away) - low;
        if (m < reach) { float w = quick_exp(m * fall); sum += w; top += w * kept_log[k]; }
    }
    return top / sum;
#endif
}

/* Average of all sizes and materials that could give these heights, each weighted by how well it fits. optical_um uses
   brightness alone. Many sizes above 2 um look alike, so um also asks which of them fits the flight time.
   A particle that fits no sphere well, because it is long or rough, gives a large misfit everywhere. Its brightness then says less, so
   all misfits are divided by `ease`, the best one per signal to spare. Otherwise brightness would drown out the flight time.
   Whole sizes are skipped with the smallest and largest brightness of all materials. Nothing that counts is lost. */
static void size_from_all(const finder *f, const stretch *st, particle *p)
{
    const instrument *ins = f->ins;
    sight g; int many = 0, spare = -2; uint32_t each[MAX_MATERIALS]; memset(&g, 0, sizeof g);
    for (int s = 0; s < ins->signals; s++) {
        int c = ins->fit_signal[s][1]; float h = p->height[ins->fit_signal[s][0]][c], e = 1.2f * st->noise[c] / f->gain[ins->fit_signal[s][0]][c], a = fabsf(h) > e ? fabsf(h) : e;
        if (h == 0) continue;
        spare++;
        int32_t o = (int32_t)(1000 * quick_log(a) + 3000.5f); o = o < 0 ? 0 : o > 0x7fff ? 0x7fff : o;
        g.seen[s] = (int16_t)o; g.most[s] = h > 0 ? 0x7fff : (int16_t)o;                  /* at its limit: at least this bright */
        g.trust[s] = (int16_t)(2 * 64 * 32.768f / sqrtf(TRUST * TRUST + (e / a) * (e / a)));
    }
    const int sizes = ins->fit_sizes, materials = ins->materials; const float *lu = ins->fit_log_um;
    const bool timed = p->flight_um > 0.6f;
    const float sure = timed ? ONE * 4 / (DENSITY_SPREAD * DENSITY_SPREAD) : 0, middle = timed ? quick_log(p->flight_um / DENSITY_ROOT) : 0;
    uint32_t low = 1u << 30, low_timed = 1u << 30; const float most_ease = !timed || p->flight_um < 1.2f ? MOST_EASE : p->flight_um < 2.4f ? 1 + (MOST_EASE - 1) * (2.4f - p->flight_um) / 1.2f : 1; float ease = most_ease; const float each_spare = 1.0f / (ONE * (spare > 1 ? spare : 1));
    int guess = (int)(((timed ? middle : quick_log(p->um)) - lu[0]) / (lu[1] - lu[0]) + 0.5f);
    guess = guess < 0 ? 0 : guess > sizes - 1 ? sizes - 1 : guess;
    for (int k = -1; k < sizes; k++) {                                                  /* the likeliest size first */
        int i = k < 0 ? guess : k; if (k == guess) continue;
        uint32_t cut = low + (uint32_t)(MATTERS * ease), extra = 0;
        if (timed) {
            const float away = lu[i] - middle, d = sure * away * away; extra = (uint32_t)(ease * d);
            const uint32_t c = low_timed + (d < MATTERS ? (uint32_t)(ease * (MATTERS - d)) : 0); if (c > cut) cut = c;
        }
        if (within(&g, ins->fit_range[i][0], ins->fit_range[i][1]) > cut) continue;
        misfits(&g, ins->fit + i * materials * MAX_SIGNALS, materials, each);
        for (int j = 0; j < materials; j++) {
            const uint32_t sum = each[j]; if (sum > cut || many == MOST_KEPT) continue;
            kept_miss[many] = sum; kept_log[many++] = lu[i];
            if (sum < low) low = sum;
            if (sum + extra < low_timed) low_timed = sum + extra;
        }
        ease = low * each_spare; ease = ease < 1 ? 1 : ease > most_ease ? most_ease : ease;
    }
    if (timed) {                                                                        /* once more, now that ease is settled */
        low_timed = 1u << 30;
        for (int k = 0; k < many; k++) { const float away = kept_log[k] - middle; const uint32_t m = kept_miss[k] + (uint32_t)(sure * ease * away * away); if (m < low_timed) low_timed = m; }
    }
    p->um = p->optical_um = quick_exp(weighted(many, low, 0, middle, ease)); p->misfit = low * (1.0f / ONE);
    if (timed) p->um = quick_exp(weighted(many, low_timed, sure * ease, middle, ease));
}

/* Samples of one sensor from the ring, less the steady light. Returns whether the sensor hit its limit. */
static bool take(const finder *f, const stretch *st, int sensor, int from, int count, float *out)
{
    const int16_t *past = f->past[sensor]; const unsigned at = ((unsigned)st->from + (unsigned)from) & (HISTORY - 1); const float slope = st->slope[sensor], base = st->base[sensor] + slope * from;
    const int first = at + (unsigned)count > HISTORY ? (int)(HISTORY - at) : count;                        /* up to the end of the ring, then on from its start */
    int32_t most = floats(out, past + at, base, slope, first);
    if (first < count) { int32_t more = floats(out + first, past, base + slope * first, slope, count - first); if (more > most) most = more; }
    return most >= f->ins->limit;
}

static void look(finder *f, const stretch *st, bool hurry)
{
    static float ring_[MAX_GROUP + 8], side[MAX_GROUP + 4]; float *const ring = ring_ + 2;
    static peak violet[MAX_PEAKS + 8], angle[MAX_PEAKS]; static candidate cand[MAX_PEAKS + 8];
    const instrument *ins = f->ins; const int n = st->n; int nv = 0, na = 0, which = 0;

    /* violet signals. Where the sensor is at its limit nothing else can be seen, and the angle sensors have to give the time */
    float mid[8]; const float limit = ins->limit - st->base[VIOLET];
    if (take(f, st, VIOLET, 0, n, y)) for (int i = 0; i < n && nv < 8; i++) if (y[i] >= limit) {
        int j = i; while (j < n && y[j] >= limit) j++;
        int end = j + 7; while (end < n && y[end] > 2 * st->noise[VIOLET] && y[end] <= y[end - 1]) end++;      /* until it has settled */
        mid[nv++] = 0.5f * (i + j - 1);
        int begin = i > 4 ? i - 4 : 0; while (begin > 0 && i - begin < SPAN && y[begin - 1] > 2 * st->noise[VIOLET]) begin--;      /* and from its first rise */
        for (int q = begin; q < end && q < n; q++) y[q] = 0;
        i = end;
    }
    int more = peaks(ins, 1, 0, n, st->noise[VIOLET], st->found_noise, violet + nv);
    if (nv + more > MAX_PEAKS) more = MAX_PEAKS - nv;
    const int total = nv + more; int lo = n, hi = 0;
    for (int i = 0; i < total; i++) {                                                     /* where their green and red signals can be */
        float t = i < nv ? mid[i] : violet[i].t; int room = f->room[i < nv ? 2 : violet[i].height > f->dim];
        if (t - room < lo) lo = (int)(t - room);
        if (t + 6 > hi) hi = (int)(t + 6);
    }
    if (lo < 0) lo = 0;
    if (hi > n) hi = n;

    if (hi - lo > SPAN) {
        /* the sensors that give the time, added up. The ring is first made exactly as fast as the 45 degree sensor */
        const int wide = hi - lo; bool full = take(f, st, RING, lo, wide, ring), full45 = take(f, st, SIDE45, lo, wide, side);
        which = full ? (full45 ? 2 : 1) : 0; const float *m = ins->mix[which], *e = ins->even;
        fill(y + lo, 0, wide);
        if (which == 0) {
            float c[EVEN]; for (int k = 0; k < EVEN; k++) c[k] = m[RING] * e[k];
            ring[-2] = ring[-1] = ring[0]; ring[wide] = ring[wide + 1] = ring[wide - 1];
            slide(y + lo, ring - EVEN / 2, c, EVEN, wide); add(y + lo, side, m[SIDE45], wide);
        } else if (which == 1) add(y + lo, side, m[SIDE45], wide);
        else {
            for (int s = SIDE90; s <= TILTED; s++) { if (take(f, st, s, lo, wide, side) && s != SIDE135) which = 3; add(y + lo, side, m[s], wide); }
            if (which == 3) { fill(y + lo, 0, wide); take(f, st, SIDE135, lo, wide, side); add(y + lo, side, ins->mix[3][SIDE135], wide); }
        }
        float mn = st->mixed_noise[which];
        na = peaks(ins, which >= 2 ? 2 : 0, lo, hi, mn, mn * st->found_noise / st->noise[VIOLET], angle);
    }
    for (int i = 0; i < nv; i++) {
        int k = -1; for (int a = 0; a < na; a++) if (fabsf(angle[a].t - mid[i]) < 1.5f && (k < 0 || angle[a].height > angle[k].height)) k = a;
        if (k >= 0) violet[i] = angle[k];
        else violet[i] = (peak){ .t = mid[i], .error = 0.3f, .snr = 1000, .width = ins->usual[1] };
        violet[i].height = limit; violet[i].log_height = quick_log(limit);
    }

    const float off = 0.018f + f->gap_error, scale1 = f->speed / f->gap[0], scale2 = f->speed / f->gap[1];
    const float size1 = (1 - off) * ins->first[0], size2 = (1 - off) * ins->second[0];
    const float far1 = (1 + off) * ins->first[ins->sizes - 1], far2 = (1 + off) * ins->second[ins->sizes - 1];
    for (int i = 0; i < total; i++) {
        candidate *c = &cand[i]; *c = (candidate){ .violet = violet[i], .clipped = i < nv, .fit = 1e9f, .second_best = 1e9f, .g = -1, .r = -1 };
        const peak *v = &c->violet; c->optical_um = optical_from_violet(ins, v->log_height - f->log_gain[BLUE]);
        for (int r = 0; r < na; r++) {
            float b = (v->t - angle[r].t) * scale2; if (b < size2 || b > far2) continue;
            for (int g = 0; g < r; g++) {
                float a = (angle[r].t - angle[g].t) * scale1, um; int k; if (a < size1 || a > far1) continue;
                float e = flight_size(f, &angle[g], &angle[r], v, &k, &um);
                if (e > BAD_FIT) continue;
                if (which == 0) {
                    float dg = angle[g].log_height - f->log_gain[GREEN] - ins->bright[k][0], dr = angle[r].log_height - f->log_gain[RED] - ins->bright[k][1];
                    if (fabsf(dg) > ROUGHLY || fabsf(dr) > ROUGHLY || fabsf(dg - dr) > ROUGHLY) continue;
                }
                if (e < c->fit) c->second_best = c->fit, c->fit = e, c->flight_um = um, c->g = g, c->r = r;
                else if (e < c->second_best) c->second_best = e;
            }
        }
    }
    const float reach = 0.8f * f->usual_flight;
    const float begin = (int)(st->count_from - st->from) - 0.5f, end = (int)(st->count_to - st->from) - 0.5f;
    for (int i = 0; i < total; i++) {
        candidate *c = &cand[i]; const peak *v = &c->violet; particle p; memset(&p, 0, sizeof p);
        if (v->t < begin || v->t >= end) continue;                                        /* belongs to the stretch before or after */
        p.time = (st->from << 8) + (uint64_t)(int)(v->t * 256); p.clipped = c->clipped;
        p.height[BLUE][VIOLET] = (c->clipped ? -v->height : v->height) / f->gain[BLUE][VIOLET];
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
        /* heights on every angle sensor. A small particle still gives a violet signal there, which tells materials apart */
        const peak *three[COLOURS] = { p.kind == FULL ? &angle[c->g] : NULL, p.kind == FULL ? &angle[c->r] : NULL, v };
        if (p.kind == FULL) {
            p.flight[0] = three[1]->t - three[0]->t; p.flight[1] = three[2]->t - three[1]->t;
            p.flight_um = c->flight_um;
        }
        for (int q = 0; q < COLOURS; q++) if (three[q]) {
            int at = (int)(three[q]->t + TAPS + 0.5f) - TAPS, w = (int)(three[q]->width + 0.5f), ph = (int)((three[q]->t - at + 0.5f) * PHASES);
            if (ph > PHASES - 1) ph = PHASES - 1;
            for (int s = 0; s < VIOLET; s++) {
                float near[TAPS + 1], a = 0; bool stop = take(f, st, s, at - TAPS / 2, TAPS, near);
                if (stop) a = -(ins->limit - st->base[s]), p.clipped = true;
                else {
                    for (int k = 0; k < TAPS; k++) a += ins->pulse[s > SIDE45 ? 2 : 0].project[w][k][ph] * near[k];
                    if (a < 0.5f * st->noise[s]) a = 0.5f * st->noise[s];
                }
                p.height[q][s] = a / f->gain[q][s];
            }
        }
        if (p.optical_um > FIT_FROM) { if (hurry) p.rough = true; else size_from_all(f, st, &p); }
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
