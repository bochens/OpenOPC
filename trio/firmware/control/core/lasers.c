#include "lasers.h"
#include "sensors.h"
#include <math.h>
#include <string.h>

/* The setting is divided by 3 (R706, R707) and set across R710, with R711
 * added when the FULL jumper is off. R709 / R712 mirrors it 100 times larger
 * into the laser. Red and violet have the same circuit with other values.
 * r10, r11: the two resistors that set the current. */
#define MA_PER_V(r10) (1000.0f / 3.0f / (r10) * 100.0f)
#define SET_MAX_V 3.3f
#define LOW_MA(r10, r11) (SET_MAX_V * MA_PER_V((r10) + (r11)))
#define DRIVER(r10, r11, v, shine, first, step, reach, up, down)                      \
    {SET_MAX_V * MA_PER_V(r10), LOW_MA(r10, r11), MA_PER_V(r10), v, shine, first, step, reach, up, down}
/* Data sheets, at 25 C: green begins to shine at 30 mA, 45 at most. Violet at 50
 * and red at 65, without a highest value. So 60, 85 and 95 mA leave room for a
 * poor or warm one. A poor red laser may not shine yet at the 90 mA that its
 * driver allows without the FULL jumper. So red may go to 100 mA before there
 * is a trap signal to store. There it gives about 33 mW, half of what violet
 * gives at its first limit. */
const laser_driver_t laser_drivers[LASERS] = {
    [GREEN] = DRIVER(825.0f, 820.0f, 9.13f, 60, LOW_MA(825.0f, 820.0f), 5, 10, 10, 20),
    [RED] = DRIVER(732.0f, 487.0f, 6.17f, 95, 100, 5, 10, 10, 20),
    [VIOLET] = DRIVER(383.0f, 820.0f, 9.13f, 85, LOW_MA(383.0f, 820.0f), 10, 20, 20, 40),
};
const char *const laser_names[LASERS] = {"green", "red", "violet"};

#define LEAST_MA 25.0f            /* the jumper is recognised here */
#define SET_TAU_MS 31.3f          /* R706 || R707 with C705 */
#define TEMP_MIN_C 0.0f
#define TEMP_MAX_C 60.0f
/* The 9.13 V supply needs about 9.5 V at the plug. */
#define INPUT_LOW_V 10.5f
#define INPUT_GONE_V 10.0f
#define INPUT_START_V 11.0f
#define DEAD_V 0.3f               /* a laser's supply when it is cut */
#define SUPPLY_OFF_V 1.0f
#define ZERO_MAX_MA 4.0f
#define MATCH_MA 4.0f             /* what the amplifiers may be off by */
#define MATCH_SHARE 0.10f

#define SETTLE_MS 5u              /* after the enable line moved */
#define POWER_MS 500u             /* for a laser's supply to come up or go away */
#define CHECK_MS 50u
#define ARM_MS 50u
#define STEP_MS 200u
#define OPEN_MS 20u
#define CUT_TEST_MS 100u
#define CUT_FAILS 3
#define WRONG_MS 20u
#define SAMPLES_MS 300u

#define PROBE_EVERY_MS 20000u     /* one laser each time, so each once a minute */
#define PROBE_FADE_MS 250u        /* 8 time constants: 0.03% is left */
#define PROBE_READ_MS 50u
#define AIM_SETTLE_MS 500u
#define AIM_READ_MS 500u
#define TRAP_LEAST_V 0.01f
#define TRAP_MS 20u
#define TRAP_SETTLE_MS 500u
#define HOLD_LOW 0.8f             /* a signal outside this range is not believed */
#define HOLD_HIGH 1.25f
#define HOLD_GAIN 0.5f            /* share of the error taken away each minute */

#define STRAY_SETTLE_MS 500u
#define STRAY_JUDGE_MS 300u        /* until stray_fast has followed */
#define STRAY_MS 100u
#define STRAY_SHARE 0.30f
#define STRAY_LEAST 0.02f         /* of the sensors' range */
#define STRAY_MOST 0.5f
#define STRAY_STORED 2.0f         /* times the stored light */

static const char *const whys[WHY_COUNT] = {
    [WHY_NOT_STARTED] = "not started",
    [WHY_STOPPED] = "stopped by command",
    [WHY_READ] = "reading done",
    [WHY_TIME_UP] = "time limit reached",
    [WHY_COVER_OPEN] = "cover is open",
    [WHY_INTERLOCK] = "cover opened",
    [WHY_SWITCHES_UNSEEN] = "both cover switches must be seen open first: take the cover off for two seconds, then close it. If this stays, a switch is stuck: replace it",
    [WHY_JUMPER_OFF] = "the FULL jumper is off, which allows only the lower current",
    [WHY_JUMPER_ON] = "remove the FULL jumper for focusing",
    [WHY_TEMP_SENSOR] = "temperature sensor open or shorted",
    [WHY_TEMP_RANGE] = "temperature out of range",
    [WHY_REAL_LASER] = "a temperature sensor is connected, so this may be a real laser",
    [WHY_STRAY_LIGHT] = "stray light changed suddenly or is too high",
    [WHY_NO_SAMPLES] = "the data processor delivers no samples",
    [WHY_TRAP] = "beam trap signal is wrong: the trap or a laser may have moved",
    [WHY_LOW_SUPPLY] = "supply voltage low",
    [WHY_LINE_STUCK] = "a cover switch line is high with the lasers disabled",
    [WHY_POWER_STUCK] = "a laser gets power although it is cut off",
    [WHY_CLAMP] = "the clamp of the laser settings does not work",
    [WHY_FAULT_LINE] = "an electronic fuse reports a fault",
    [WHY_SUPPLY] = "laser supply voltage is wrong",
    [WHY_CURRENT_AT_ZERO] = "current flows with the setting at zero",
    [WHY_CURRENT] = "current does not match the setting",
};
const char *lasers_why_text(lasers_why_t w) { return whys[w]; }

const char *lasers_state_text(lasers_state_t s)
{
    static const char *const t[] = {"off", "testing the cut-off", "checking", "checking", "rising", "on"};
    return t[s];
}

/* ---- settings and requests ---- */

void lasers_init(lasers_t *l, const lasers_cfg_t *cfg, bool must_see_open, lasers_why_t locked)
{
    memset(l, 0, sizeof *l);
    l->cfg = *cfg;
    l->must_see_open = must_see_open;
    l->locked = l->why = locked;
    l->why_laser = l->probing = -1;
    for (int k = 0; k < LASERS; k++) {
        float *limit = &l->cfg.limit_ma[k];
        if (!(*limit >= LEAST_MA && *limit <= laser_drivers[k].full_ma))
            *limit = laser_drivers[k].low_ma;
        l->temp_c[k] = l->light[k] = NAN;
    }
}

const char *lasers_store_point(lasers_cfg_t *c, int k, float ma, float v)
{
    float *x = c->point_ma[k], *y = c->point_v[k];
    int i = 0, *n = &c->points[k];
    if (!(v >= TRAP_LEAST_V))
        return "trap signal too weak: raise the current above the laser's threshold";
    while (i < *n && x[i] < ma - 2.0f)
        i++;
    if (i == *n || x[i] > ma + 2.0f) {
        if (*n == LASERS_POINTS)
            return "all points are used: clear them first";
        for (int j = (*n)++; j > i; j--) {
            x[j] = x[j - 1];
            y[j] = y[j - 1];
        }
    }
    x[i] = ma;
    y[i] = v;
    return NULL;
}

const char *lasers_store_stray(lasers_cfg_t *c, const lasers_t *l)
{
    if (l->state != LASERS_ON || l->mode != LASERS_NORMAL || !l->stray_known)
        return "the lasers must have been on for a second";
    for (int k = 0; k < LASERS; k++)
        c->stray_ma[k] = l->target_ma[k];
    c->stray = fmaxf(l->stray_slow, 1e-6f);
    return NULL;
}

/* Only as far as someone has checked the instrument for leaking light */
static float checked_limit(const lasers_cfg_t *c, int k)
{
    const laser_driver_t *d = &laser_drivers[k];
    int n = c->points[k];
    return n ? fmaxf(d->first_ma, c->point_ma[k][n - 1] + d->reach_ma) : d->first_ma;
}

static float mode_limit(const lasers_t *l, lasers_mode_t mode, int k)
{
    const laser_driver_t *d = &laser_drivers[k];
    return mode == LASERS_FOCUS ? d->low_ma : mode == LASERS_TEST ? d->full_ma :
           mode == LASERS_AIM ? fminf(d->shine_ma, l->cfg.limit_ma[k]) : l->cfg.limit_ma[k];
}

const char *lasers_start(lasers_t *l, lasers_mode_t mode, const float ma[LASERS])
{
    int n = 0;
    for (int k = 0; k < LASERS; k++) {
        if (ma[k] == 0)
            continue;
        n++;
        if (!(ma[k] >= LEAST_MA))
            return "each current must be 0 or at least 25 mA";
        if (ma[k] > mode_limit(l, mode, k))
            return mode == LASERS_FOCUS ? "above the limit for focusing" : "above the current limit";
        if (mode == LASERS_NORMAL && ma[k] > checked_limit(&l->cfg, k))
            return "go up in small steps, and store the trap signal at each step";
    }
    if (!n)
        return "no laser chosen";
    if ((mode == LASERS_FOCUS || mode == LASERS_AIM) && n > 1)
        return "one laser at a time";
    if (l->locked)
        return "locked by a fault: repair the board, then send: laser unlock";
    if (l->start_request || l->stop_request || l->store_request || l->probing >= 0)
        return "busy, try again";
    if (l->state > LASERS_CUT_TEST && (l->state != LASERS_ON || mode != l->mode))
        return "lasers are busy: switch them off first";
    for (int k = 0; k < LASERS; k++)
        l->request_ma[k] = ma[k];
    l->request_mode = mode;
    l->start_request = true;
    return NULL;
}

void lasers_stop(lasers_t *l) { l->stop_request = true; }
const char *lasers_unlock(lasers_t *l)
{
    /* A request that waits would clear a lock that comes later. */
    if (!l->locked)
        return "not locked";
    l->unlock_request = true;
    return NULL;
}
void lasers_cover_interrupt(lasers_t *l) { l->cover_dropped = true; }

const char *lasers_read_trap(lasers_t *l)
{
    if (l->state != LASERS_ON || l->mode != LASERS_NORMAL)
        return "needs the lasers on";
    if (l->store_request || l->probing >= 0)
        return "busy, try again";
    l->store_done = false;
    l->store_request = true;
    return NULL;
}

/* ---- helpers ---- */

static void go(lasers_t *l, lasers_state_t s)
{
    l->state = s;
    l->t = 0;
}

static void off(lasers_t *l, lasers_why_t why, int k)
{
    l->why = why;
    l->why_laser = k;
    if (why >= WHY_LOCKS)
        l->locked = why;
    l->stops++;
    l->off_ms = 0;
    l->start_request = l->store_request = false;
    l->probing = -1;
    memset(l->bad_ms, 0, sizeof l->bad_ms);
    for (int i = 0; i < LASERS; i++) {
        l->set_ma[i] = l->target_ma[i] = l->trim_ma[i] = 0;
        l->light[i] = NAN;
        l->light_odd[i] = false;
    }
    go(l, LASERS_OFF);
}

/* True once something has been wrong for so many readings in a row */
static bool lasting(lasers_t *l, lasers_why_t w, bool wrong, uint32_t ms)
{
    l->bad_ms[w] = wrong ? l->bad_ms[w] + 1 : 0;
    return l->bad_ms[w] >= ms;
}

static float scale(const lasers_t *l, int k)
{
    const laser_driver_t *d = &laser_drivers[k];
    return l->jumper_known[k] && !l->jumper_on[k] ? d->full_ma / d->low_ma : 1;
}

/* The setting that gives the wanted current */
static float goal(const lasers_t *l, int k)
{
    float ma = l->target_ma[k] ? l->target_ma[k] + l->trim_ma[k] : 0;
    return fminf(ma * scale(l, k), laser_drivers[k].full_ma);
}

/* ---- checks ---- */

/* With the enable line low nothing may have power, and nothing may be high but
 * COVER_MID with both switches open. This runs all the time, also with the
 * cover open. */
static bool dark_checks(lasers_t *l, const lasers_in_t *in)
{
    /* Without a supply the lines mean nothing. When it comes back, everything
     * gets the same time to settle as after a stop. */
    if (!(in->input_v >= INPUT_GONE_V)) {
        l->off_ms = 0;
        l->bad_ms[WHY_POWER_STUCK] = l->bad_ms[WHY_CLAMP] = 0;
        l->bad_ms[WHY_LINE_STUCK] = l->bad_ms[WHY_FAULT_LINE] = 0;
        return true;
    }
    int live = -1;
    for (int k = 0; k < LASERS; k++)
        if (!(in->laser_v[k] < DEAD_V))
            live = k;
    if (l->off_ms > POWER_MS && lasting(l, WHY_POWER_STUCK, live >= 0, WRONG_MS)) {
        off(l, WHY_POWER_STUCK, live);
        return false;
    }
    if (l->off_ms > POWER_MS && lasting(l, WHY_CLAMP, !in->clamped, WRONG_MS)) {
        off(l, WHY_CLAMP, -1);
        return false;
    }
    if (l->off_ms > SETTLE_MS && lasting(l, WHY_LINE_STUCK, in->cover_ok, WRONG_MS)) {
        off(l, WHY_LINE_STUCK, -1);
        return false;
    }
    bool fuses = in->fuse_ok[GREEN] && in->fuse_ok[RED] && in->fuse_ok[VIOLET];
    if (l->off_ms > POWER_MS && lasting(l, WHY_FAULT_LINE, !fuses, WRONG_MS)) {
        off(l, WHY_FAULT_LINE, !in->fuse_ok[GREEN] ? GREEN : !in->fuse_ok[RED] ? RED : VIOLET);
        return false;
    }
    return true;
}

/* What a sound board must show while the lasers run. Anything else locks. */
static bool board_checks(lasers_t *l, const lasers_in_t *in)
{
    for (int k = 0; k < LASERS; k++) {
        /* The current follows the setting with a time constant that parts make
         * uncertain by some 10%. */
        float want = l->set_ma[k] / scale(l, k);
        l->expect_ma[k] += (want - l->expect_ma[k]) / SET_TAU_MS;
        float moving = fabsf(want - l->expect_ma[k]);
        float expect = l->expect_ma[k];
        if (!l->jumper_known[k] && l->set_ma[k] > 0) {
            /* With the jumper off it is less than half. Which one is decided below. */
            if (in->current_ma[k] < expect)
                expect = fmaxf(in->current_ma[k], expect * 0.25f);
        }
        float wrong = fabsf(in->current_ma[k] - expect) - MATCH_MA - MATCH_SHARE * expect - 0.2f * moving;
        uint32_t *bad = &l->wrong_ms[k];
        *bad = wrong <= 0 ? 0 : *bad + 1; /* also counts readings that are no numbers */
        float limit = mode_limit(l, l->mode, k);
        l->high_ms[k] = in->current_ma[k] <= limit * (1 + MATCH_SHARE) + 1 ? 0 : l->high_ms[k] + 1;
        if (*bad >= WRONG_MS || l->high_ms[k] >= 2) {
            off(l, l->set_ma[k] > 0 ? WHY_CURRENT : WHY_CURRENT_AT_ZERO, k);
            return false;
        }
        if (l->state == LASERS_ARM && l->t < POWER_MS)
            continue; /* still coming up */
        bool bad_v = !(fabsf(in->laser_v[k] - laser_drivers[k].supply_v) < SUPPLY_OFF_V);
        l->supply_ms[k] = bad_v ? l->supply_ms[k] + 1 : 0;
        if (l->supply_ms[k] >= WRONG_MS) {
            off(l, WHY_SUPPLY, k);
            return false;
        }
    }
    for (int k = 0; k < LASERS; k++) {
        l->fuse_ms[k] = in->fuse_ok[k] ? 0 : l->fuse_ms[k] + 1;
        if (l->fuse_ms[k] >= 2 && l->state != LASERS_ARM) {
            off(l, WHY_FAULT_LINE, k);
            return false;
        }
    }
    if (lasting(l, WHY_CLAMP, in->clamped && l->t > SETTLE_MS, WRONG_MS)) {
        off(l, WHY_CLAMP, -1);
        return false;
    }
    return true;
}

static bool warmth_checks(lasers_t *l, const lasers_in_t *in)
{
    for (int k = 0; k < LASERS; k++) {
        if (l->mode == LASERS_TEST) {
            if (!(in->temp_ratio[k] > 0.97f)) {
                off(l, WHY_REAL_LASER, k);
                return false;
            }
            continue;
        }
        if ((l->mode == LASERS_FOCUS || l->mode == LASERS_AIM) && !l->target_ma[k])
            continue; /* the others may be unplugged */
        bool odd = isnan(l->temp_c[k]);
        bool far = !odd && !(l->temp_c[k] >= TEMP_MIN_C && l->temp_c[k] <= TEMP_MAX_C);
        if (odd || far) {
            off(l, odd ? WHY_TEMP_SENSOR : WHY_TEMP_RANGE, k);
            return false;
        }
    }
    return true;
}

static bool stray_fault(lasers_t *l, const lasers_in_t *in)
{
    if (l->mode != LASERS_NORMAL)
        return false;
    float stray = in->stray - l->stray_dark;
    if (!(stray < STRAY_MOST))
        return ++l->stray_ms >= STRAY_MS;
    if (l->state != LASERS_ON) /* other currents, other light */
        l->stray_known = false;
    if (l->state != LASERS_ON || l->probing >= 0 || ++l->stray_t < STRAY_SETTLE_MS) {
        /* While one laser is alone, stray_slow stays. The light of before must
         * come back afterwards. */
        if (l->state != LASERS_ON || l->probing >= 0)
            l->stray_t = 0;
        l->stray_ms = 0;
        return false;
    }
    if (l->stray_t == STRAY_SETTLE_MS) {
        l->stray_fast = stray;
        if (!l->stray_known)
            l->stray_slow = stray;
        l->stray_known = true;
    }
    l->stray_fast += (stray - l->stray_fast) / 100.0f;
    if (l->stray_t < STRAY_SETTLE_MS + STRAY_JUDGE_MS)
        return false;
    l->stray_slow += (stray - l->stray_slow) / 10000.0f;
    float allowed = fmaxf(STRAY_LEAST, STRAY_SHARE * fabsf(l->stray_slow));
    bool odd = fabsf(l->stray_fast - l->stray_slow) > allowed;
    bool same = l->cfg.stray > 0;
    for (int k = 0; k < LASERS; k++)
        same &= fabsf(l->target_ma[k] - l->cfg.stray_ma[k]) < 2;
    odd |= same && l->stray_fast > fmaxf(STRAY_LEAST + l->cfg.stray, STRAY_STORED * l->cfg.stray);
    l->stray_ms = odd ? l->stray_ms + 1 : 0;
    return l->stray_ms >= STRAY_MS;
}

/* All lasers together: their trap signal may not jump. Which of them changed
 * slowly is seen when each is alone. */
static bool trap_fault(lasers_t *l, const lasers_in_t *in)
{
    if (l->mode != LASERS_NORMAL || l->state != LASERS_ON || l->probing >= 0 || l->t < TRAP_SETTLE_MS) {
        l->trap_ref = 0;
        l->trap_ms = 0;
        return false;
    }
    float v = in->trap_v - l->dark_v;
    bool shines = false;
    for (int k = 0; k < LASERS; k++)
        shines |= l->current_ma[k] >= laser_drivers[k].shine_ma;
    if (shines && !(v >= TRAP_LEAST_V))
        return ++l->trap_ms >= TRAP_MS; /* the photodiode sees nothing */
    if (!(l->trap_ref > 0))
        l->trap_ref = fmaxf(v, 1e-6f);
    if (l->trap_ref < TRAP_LEAST_V)
        return false; /* lasers that may not shine yet: too weak to judge */
    bool odd = !(v > 0.7f * l->trap_ref && v < 1.4f * l->trap_ref);
    l->trap_ms = odd ? l->trap_ms + 1 : 0;
    if (!odd)
        l->trap_ref += (v - l->trap_ref) / 10000.0f;
    return l->trap_ms >= TRAP_MS;
}

/* ---- one laser alone ---- */

/* The stored trap signal for a current. Between two points on a line, below
 * the first and above the last on the line through the nearest two. slope: V
 * per mA. 0 if nothing is stored. */
static float stored(const lasers_cfg_t *c, int k, float ma, float *slope)
{
    const float *x = c->point_ma[k], *y = c->point_v[k];
    int n = c->points[k];
    *slope = 1;
    if (n == 0)
        return 0;
    if (n == 1) { /* one point gives no slope: steep is the careful guess */
        *slope = y[0] / (0.4f * x[0]);
        return fabsf(ma - x[0]) < 2 ? y[0] : 0;
    }
    int i = 1;
    while (i < n - 1 && ma > x[i])
        i++;
    *slope = fmaxf((y[i] - y[i - 1]) / (x[i] - x[i - 1]), 1e-6f);
    return y[i - 1] + *slope * (ma - x[i - 1]);
}

/* A reading of laser k alone has come in. False if it is far off. */
static bool judge(lasers_t *l, int k, float v)
{
    const laser_driver_t *d = &laser_drivers[k];
    const lasers_cfg_t *c = &l->cfg;
    float slope, now = l->current_ma[k];
    l->probe_ma[k] = now;
    l->probe_v[k] = v;
    if (!(v >= TRAP_LEAST_V) && now >= d->shine_ma)
        return false;
    if (c->points[k] == 1 && now > c->point_ma[k][0] && !(v > 0.5f * c->point_v[k][0]))
        return false; /* one point gives no slope, but more current gives more light */
    float expected = stored(c, k, now, &slope);
    if (c->points[k] && expected > 0.2f * c->point_v[k][c->points[k] - 1] &&
        !(v > 0.5f * expected && v < 2.0f * expected))
        return false;
    float want = stored(c, k, l->target_ma[k], &slope);
    l->light[k] = NAN;
    l->light_odd[k] = false;
    if (!(want >= TRAP_LEAST_V)) {
        l->trim_ma[k] = 0;
        return true;
    }
    l->light[k] = v / want;
    if (!c->hold_light)
        return true;
    if (l->target_ma[k] > c->point_ma[k][c->points[k] - 1] + 2) {
        l->trim_ma[k] = 0; /* on the way to the next point to store: want is only a guess */
        return true;
    }
    if (!(l->light[k] > HOLD_LOW && l->light[k] < HOLD_HIGH)) {
        /* Dust or a moved photodiode also looks like this. More current would
         * then be wrong. */
        l->light_odd[k] = true;
        l->trim_ma[k] = fminf(l->trim_ma[k], 0);
        return true;
    }
    float top = fminf(l->cfg.limit_ma[k], c->point_ma[k][c->points[k] - 1]);
    if (!l->jumper_on[k])
        top = fminf(top, d->low_ma);
    float up = fmaxf(0, fminf(d->hold_up_ma, top - l->target_ma[k]));
    float down = -fminf(d->hold_down_ma, l->target_ma[k] - LEAST_MA);
    float trim = l->trim_ma[k] + HOLD_GAIN * (want - v) / slope;
    l->trim_ma[k] = fmaxf(down, fminf(up, trim));
    return true;
}

/* Every 20 s two of the lasers go dark for a third of a second, and the trap
 * photodiode sees the third alone. */
static bool probe(lasers_t *l, const lasers_in_t *in)
{
    if (l->probing < 0) {
        if (l->store_request) {
            l->store_request = false;
            l->left_to_store = 0;
            for (int k = 0; k < LASERS; k++)
                l->left_to_store |= (l->target_ma[k] > 0) << k;
        }
        bool due = ++l->probe_wait >= PROBE_EVERY_MS;
        if (l->mode != LASERS_NORMAL || l->t < TRAP_SETTLE_MS || !(due || l->left_to_store))
            return true;
        l->probe_wait = 0;
        int k = l->next_probe;
        for (int i = 0; i < LASERS; i++, k = (k + 1) % LASERS)
            if (l->left_to_store ? l->left_to_store >> k & 1 : l->target_ma[k] > 0)
                break;
        l->probing = k;
        l->next_probe = (k + 1) % LASERS;
        l->probe_t = 0;
        l->probe_sum = 0;
        l->probe_full = false;
    }
    int k = l->probing;
    uint32_t t = l->probe_t++;
    for (int i = 0; i < LASERS; i++)
        l->set_ma[i] = i == k || t >= PROBE_FADE_MS + PROBE_READ_MS ? goal(l, i) : 0;
    if (t >= PROBE_FADE_MS && t < PROBE_FADE_MS + PROBE_READ_MS) {
        l->probe_sum += in->trap_v;
        l->probe_full |= in->trap_full;
    }
    if (t == PROBE_FADE_MS + PROBE_READ_MS) {
        float v = l->probe_sum / PROBE_READ_MS - l->dark_v;
        if (l->probe_full || !judge(l, k, v)) {
            off(l, WHY_TRAP, k);
            return false;
        }
    }
    if (t >= 2 * PROBE_FADE_MS + PROBE_READ_MS) {
        l->probing = -1;
        l->t = TRAP_SETTLE_MS;
        if (l->left_to_store) {
            l->left_to_store &= ~(1 << k);
            l->store_done = !l->left_to_store;
        }
    }
    return true;
}

/* For aiming: one reading of the only laser that is on, then off. */
static void aim(lasers_t *l, const lasers_in_t *in)
{
    int k = l->target_ma[GREEN] > 0 ? GREEN : l->target_ma[RED] > 0 ? RED : VIOLET;
    if (l->t < AIM_SETTLE_MS)
        return;
    if (l->t < AIM_SETTLE_MS + AIM_READ_MS) {
        l->probe_sum += in->trap_v;
        l->probe_full |= in->trap_full;
        return;
    }
    l->probe_ma[k] = l->current_ma[k];
    l->probe_v[k] = l->probe_full ? NAN : l->probe_sum / AIM_READ_MS - l->dark_v;
    l->store_done = true;
    off(l, WHY_READ, k);
}

/* ---- states ---- */

static void take_request(lasers_t *l)
{
    l->start_request = false;
    for (int k = 0; k < LASERS; k++) {
        l->target_ma[k] = l->request_ma[k];
        l->trim_ma[k] = 0;
        l->light[k] = NAN;
        l->light_odd[k] = false;
    }
}

static void state_off(lasers_t *l, const lasers_in_t *in)
{
    l->off_ms++;
    if (l->unlock_request && l->locked) {
        l->locked = WHY_NOT_STARTED;
        l->must_see_open = true; /* and pass the cut-off test */
        l->seen_open = l->tested = false;
        l->cut_fails = 0;
    }
    l->unlock_request = false;
    if (l->locked) {
        l->start_request = false;
        return;
    }
    if (!dark_checks(l, in))
        return;
    /* With the enable line low, COVER_MID is high only if both cover switches
     * are open. Seeing that proves that neither is stuck closed. */
    l->open_ms = in->cover_mid ? l->open_ms + 1 : 0;
    l->shut_ms = in->cover_mid ? 0 : l->shut_ms + 1;
    if (l->shut_ms >= OPEN_MS)
        l->tested = false; /* once each time the cover comes off */
    if (l->open_ms >= OPEN_MS && !l->tested)
        l->untested = true;
    if (l->open_ms >= OPEN_MS && l->off_ms > POWER_MS + WRONG_MS && !l->tested &&
        in->input_v > INPUT_LOW_V) {
        if (l->start_request)
            off(l, WHY_COVER_OPEN, -1);
        go(l, LASERS_CUT_TEST);
        return;
    }
    if (!l->start_request)
        return;
    l->mode = l->request_mode;
    take_request(l);
    l->why = WHY_NOT_STARTED;
    l->why_laser = -1;
    l->total_ms = l->lost_ms = l->stray_ms = l->trap_ms = 0;
    l->probe_wait = PROBE_EVERY_MS - 5000; /* the first one soon */
    l->next_probe = 0;
    l->left_to_store = 0;
    l->store_done = l->probe_full = false;
    l->probe_sum = 0;
    memset(l->bad_ms, 0, sizeof l->bad_ms);
    for (int k = 0; k < LASERS; k++) {
        l->jumper_known[k] = l->jumper_on[k] = false;
        l->set_ma[k] = l->expect_ma[k] = 0;
        l->wrong_ms[k] = l->high_ms[k] = l->supply_ms[k] = l->fuse_ms[k] = 0;
    }
    go(l, LASERS_CHECK);
}

/* The cover is off, the enable line is high and all settings are zero. No laser
 * may get power now. */
static void state_cut_test(lasers_t *l, const lasers_in_t *in)
{
    bool power = false;
    for (int k = 0; k < LASERS; k++)
        power |= !(in->laser_v[k] < DEAD_V);
    if (!(in->input_v >= INPUT_GONE_V)) { /* pulled the plug: this shows nothing */
        l->off_ms = l->open_ms = 0;
        go(l, LASERS_OFF);
        return;
    }
    if (l->t >= SETTLE_MS && (power || in->cover_ok || !in->clamped)) {
        /* Someone closing the cover right now looks the same. So it only
         * counts if the cover is still open afterwards, three times. */
        l->cut_fails++;
        l->cut_why = power ? WHY_POWER_STUCK : in->cover_ok ? WHY_LINE_STUCK : WHY_CLAMP;
        l->off_ms = l->open_ms = 0;
        go(l, LASERS_OFF);
        if (l->cut_fails >= CUT_FAILS)
            off(l, l->cut_why, -1);
        return;
    }
    if (l->t < CUT_TEST_MS)
        return;
    l->cut_fails = 0;
    l->tested = l->seen_open = true;
    l->untested = false;
    l->off_ms = 0;
    go(l, LASERS_OFF);
}

static void state_check(lasers_t *l, const lasers_in_t *in)
{
    if (!dark_checks(l, in))
        return;
    l->off_ms++;
    if (l->t < SETTLE_MS)
        return;
    if (in->cover_mid) {
        off(l, WHY_COVER_OPEN, -1);
        return;
    }
    if (l->must_see_open || l->untested) {
        off(l, WHY_SWITCHES_UNSEEN, -1);
        return;
    }
    if (in->input_v < INPUT_START_V) {
        off(l, WHY_LOW_SUPPLY, -1);
        return;
    }
    int flows = -1;
    for (int k = 0; k < LASERS; k++)
        if (!(in->current_ma[k] < ZERO_MAX_MA))
            flows = k;
    if (lasting(l, WHY_CURRENT_AT_ZERO, flows >= 0, WRONG_MS)) {
        off(l, WHY_CURRENT_AT_ZERO, flows);
        return;
    }
    /* long enough for the checks above to have seen the supplies go away */
    if (l->t >= CHECK_MS && l->off_ms > POWER_MS + 2 * WRONG_MS) {
        l->dark_v = in->trap_v;
        l->stray_dark = in->stray;
        l->cover_dropped = false;
        go(l, LASERS_ARM);
    }
}

static void state_arm(lasers_t *l, const lasers_in_t *in)
{
    bool up = in->fuse_ok[GREEN] && in->fuse_ok[RED] && in->fuse_ok[VIOLET];
    for (int k = 0; k < LASERS; k++)
        up &= fabsf(in->laser_v[k] - laser_drivers[k].supply_v) < SUPPLY_OFF_V;
    if ((up && l->t >= ARM_MS) || l->t > POWER_MS + WRONG_MS)
        go(l, LASERS_RAMP);
}

/* The same setting gives less than half the current with the jumper off. */
static bool find_jumper(lasers_t *l, const lasers_in_t *in, int k)
{
    const laser_driver_t *d = &laser_drivers[k];
    float low = l->set_ma[k] * d->low_ma / d->full_ma;
    bool on = fabsf(in->current_ma[k] - l->set_ma[k]) <= MATCH_MA;
    bool is_off = fabsf(in->current_ma[k] - low) <= MATCH_MA;
    if (on == is_off) {
        off(l, WHY_CURRENT, k);
        return false;
    }
    if (l->mode == LASERS_FOCUS && on) {
        off(l, WHY_JUMPER_ON, k);
        return false;
    }
    if (l->mode == LASERS_NORMAL && is_off && l->target_ma[k] > d->low_ma + 0.5f) {
        off(l, WHY_JUMPER_OFF, k);
        return false;
    }
    if (is_off)
        l->target_ma[k] = fminf(l->target_ma[k], d->low_ma);
    l->jumper_known[k] = true;
    l->jumper_on[k] = on;
    l->expect_ma[k] = in->current_ma[k];
    return true;
}

static void state_ramp(lasers_t *l, const lasers_in_t *in)
{
    if (l->t < STEP_MS)
        return;
    l->t = 0;
    bool there = true;
    for (int k = 0; k < LASERS; k++) {
        if (!l->target_ma[k]) {
            l->set_ma[k] = 0;
            continue;
        }
        if (!l->jumper_known[k] && l->set_ma[k] >= LEAST_MA && !find_jumper(l, in, k))
            return;
        float to = l->jumper_known[k] ? goal(l, k) : LEAST_MA;
        there &= l->jumper_known[k] && l->set_ma[k] == to;
        l->set_ma[k] = fminf(to, l->set_ma[k] + laser_drivers[k].step_ma * scale(l, k));
    }
    if (there)
        go(l, LASERS_ON);
}

static void state_on(lasers_t *l, const lasers_in_t *in)
{
    if (l->start_request && l->probing < 0) {
        take_request(l);
        for (int k = 0; k < LASERS; k++) {
            if (l->jumper_known[k] && !l->jumper_on[k] && l->target_ma[k] > laser_drivers[k].low_ma + 0.5f) {
                if (l->mode == LASERS_NORMAL) {
                    off(l, WHY_JUMPER_OFF, k);
                    return;
                }
                l->target_ma[k] = laser_drivers[k].low_ma;
            }
            l->set_ma[k] = fminf(l->set_ma[k], goal(l, k));
        }
        go(l, LASERS_RAMP);
        return;
    }
    for (int k = 0; k < LASERS; k++)
        l->set_ma[k] = goal(l, k);
    if (l->mode == LASERS_AIM)
        aim(l, in);
    else
        probe(l, in);
}

void lasers_tick(lasers_t *l, const lasers_in_t *in, lasers_out_t *out)
{
    for (int k = 0; k < LASERS; k++) {
        l->temp_c[k] = ntc_celsius(in->temp_ratio[k]);
        l->current_ma[k] = in->current_ma[k];
    }
    l->t++;

    if (l->stop_request) {
        l->stop_request = l->start_request = false;
        if (l->state > LASERS_CUT_TEST)
            off(l, WHY_STOPPED, -1);
        else if (l->state == LASERS_CUT_TEST)
            go(l, LASERS_OFF);
    }
    if (l->state > LASERS_CUT_TEST) {
        l->total_ms++;
        l->lost_ms = in->samples_alive ? 0 : l->lost_ms + 1;
        bool gone = !(in->input_v >= INPUT_GONE_V);
        if (lasting(l, WHY_LOW_SUPPLY, !(in->input_v >= INPUT_LOW_V), gone ? 2 : 100)) {
            off(l, WHY_LOW_SUPPLY, -1); /* first: a pulled plug must not look like a broken board */
        } else if (l->state >= LASERS_ARM && l->t > SETTLE_MS * (l->state == LASERS_ARM) &&
                   (l->cover_dropped || !in->cover_ok || !in->cover_mid)) {
            l->must_see_open = true;
            l->seen_open = l->tested = false;
            off(l, WHY_INTERLOCK, -1);
        } else if ((l->mode == LASERS_NORMAL || l->mode == LASERS_AIM) && l->lost_ms >= SAMPLES_MS) {
            off(l, WHY_NO_SAMPLES, -1);
        } else if (!warmth_checks(l, in) || (l->state >= LASERS_ARM && !gone && !board_checks(l, in))) {
            /* they switched off */
        } else if (l->state >= LASERS_RAMP && stray_fault(l, in)) {
            off(l, WHY_STRAY_LIGHT, -1);
        } else if (trap_fault(l, in)) {
            off(l, WHY_TRAP, -1);
        } else if ((l->mode == LASERS_FOCUS && l->total_ms >= LASERS_FOCUS_MS) ||
                   (l->mode == LASERS_AIM && l->total_ms >= LASERS_AIM_MS) ||
                   (l->mode == LASERS_TEST && l->total_ms >= LASERS_TEST_MS)) {
            off(l, WHY_TIME_UP, -1);
        }
    }

    switch (l->state) {
    case LASERS_OFF: state_off(l, in); break;
    case LASERS_CUT_TEST: state_cut_test(l, in); break;
    case LASERS_CHECK: state_check(l, in); break;
    case LASERS_ARM: state_arm(l, in); break;
    case LASERS_RAMP: state_ramp(l, in); break;
    case LASERS_ON: state_on(l, in); break;
    }

    out->enable = l->state == LASERS_CUT_TEST || l->state >= LASERS_ARM;
    for (int k = 0; k < LASERS; k++)
        out->set_v[k] = l->state >= LASERS_RAMP ? l->set_ma[k] / laser_drivers[k].ma_per_v : 0;
    out->steady = l->state == LASERS_ON && l->probing < 0 && l->t >= TRAP_SETTLE_MS;
}
