#include "laser.h"
#include "sensors.h"
#include <math.h>
#include <string.h>

/* Driver: the setting is divided by 3 (R21, R22), then sets
 * V / (R26 [+ R43]) x R27 / R30. */
#define R26 732.0f
#define R43 820.0f
#define MA_PER_V (1000.0f / 3.0f / R26 * 100.0f / 1.0f) /* JP1 on */
#define JUMPER_OFF_SCALE ((R26 + R43) / R26)

#define STEP_MA 5.0f
#define STEP_MS 200u          /* the setting settles with a 31 ms time constant */
#define CHECK_MS 50u
#define ARM_MS 50u
#define SWITCH_SETTLE_MS 5u
#define JUMPER_TIMEOUT_MS 500u
#define ZERO_MAX_MA 4.0f
#define OVER_MA 5.0f
#define MATCH_MA 4.0f         /* amplifier offsets are worth up to 2.5 mA */
#define MATCH_SHARE 0.05f
#define WRONG_MS 50u
#define OPEN_MS 20u
#define STRAY_LEARN_MS 2000u
#define STRAY_TRIP_MS 100u
#define STRAY_SHARE 0.30f
#define STRAY_MIN_NA 30.0f
#define STRAY_MAX_NA 2500.0f
#define TRAP_TRIP_MS 20u
#define HOLD_START_MS 2000u
#define HOLD_GAIN 5.0f        /* mA/s for a light error of 100% */
#define HOLD_RATE 0.2f        /* mA/s at most */
#define HOLD_LOW 0.8f         /* a signal outside this range is not believed */
#define HOLD_HIGH 1.25f
#define HOLD_NEAR 0.02f
#define TRAP_SETTLE_MS 150u
#define TRAP_USABLE 0.2f     /* near threshold the light depends on temperature */

static const char *const reasons[] = {
    [LASER_NOT_STARTED] = "not started",
    [LASER_STOPPED] = "stopped by command",
    [LASER_TIME_UP] = "time limit reached",
    [LASER_COVER_OPEN] = "cover is open",
    [LASER_INTERLOCK] = "cover opened or beam trap missing",
    [LASER_SWITCH_STUCK] = "both cover switches must be seen open first: open and close the cover. If this stays, a switch is stuck: replace it",
    [LASER_LINE_STUCK] = "COVER_OK is high with the laser disabled: wiring fault",
    [LASER_CURRENT_AT_ZERO] = "current flows with the setting at zero",
    [LASER_CURRENT_HIGH] = "current above the limit",
    [LASER_CURRENT_WRONG] = "current does not match the setting",
    [LASER_JUMPER_UNCLEAR] = "can't tell if jumper JP1 is fitted",
    [LASER_JUMPER_OFF] = "jumper JP1 is off, which allows 70 mA at most",
    [LASER_JUMPER_ON] = "remove jumper JP1 for focusing",
    [LASER_TEMP_SENSOR] = "laser temperature sensor open or shorted",
    [LASER_TEMP_RANGE] = "laser temperature out of range",
    [LASER_REAL_LASER] = "a temperature sensor is connected, so this may be the real laser",
    [LASER_STRAY_LIGHT] = "stray light changed suddenly or is too high",
    [LASER_DETECTOR] = "no samples from the detector",
    [LASER_TRAP] = "beam trap signal is wrong: the trap glass may have moved",
    [LASER_NO_TRAP_CHOICE] = "above 71 mA, first say if the trap photodiode is fitted: set monitor 1 or 2",
    [LASER_NO_TRAP_BASE] = "go up in steps of 10 mA from 71 mA, and at each step: laser monitor store",
};
_Static_assert(sizeof reasons / sizeof reasons[0] == LASER_REASONS, "reason text missing");

const char *laser_reason_text(laser_reason_t r) { return reasons[r]; }

const char *laser_state_text(laser_state_t s)
{
    static const char *const t[] = {"off", "checking", "checking", "rising", "rising", "on"};
    return t[s];
}

const char *laser_hold_text(hold_t h)
{
    static const char *const t[] = {"not used", "adjusting", "steady", "at its limit",
                                    "reading is odd"};
    return t[h];
}

const char *laser_check_limit(float ma, float mw)
{
    if (!(ma >= LASER_MIN_MA && ma <= LASER_HW_MAX_MA))
        return "limit must be 25 to 150 mA";
    if (mw > LASER_MAX_MW)
        return "more than 90 mW: choose a lower current";
    if (ma > LASER_DEFAULT_LIMIT_MA && !(mw >= LASER_LEAST_MW))
        return "above 130 mA, give the power measured at that current, 40 to 90 mW";
    return NULL;
}

void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open)
{
    memset(l, 0, sizeof *l);
    l->cfg = *cfg;
    if (!(l->cfg.limit_ma >= LASER_MIN_MA && l->cfg.limit_ma <= LASER_HW_MAX_MA))
        l->cfg.limit_ma = LASER_DEFAULT_LIMIT_MA;
    l->temp_c = l->light = NAN;
    l->scale = 1;
    l->must_see_open = must_see_open;
}

const char *laser_store_monitor(laser_cfg_t *c, float ma, float v)
{
    if (!(v >= MONITOR_MIN_V))
        return "trap signal too weak: raise the current above the laser's threshold";
    if (v > MONITOR_TOP_V)
        return "trap signal too strong to measure: is the laser turned in its holder?";
    int i = 0;
    while (i < c->monitor_n && c->monitor_ma[i] < ma - 2.0f)
        i++;
    if (i == c->monitor_n || c->monitor_ma[i] > ma + 2.0f) {
        if (c->monitor_n == MONITOR_POINTS)
            return "all points are used: laser monitor clear";
        for (int k = c->monitor_n++; k > i; k--) {
            c->monitor_ma[k] = c->monitor_ma[k - 1];
            c->monitor_v[k] = c->monitor_v[k - 1];
        }
    }
    c->monitor_ma[i] = ma;
    c->monitor_v[i] = v;
    return NULL;
}

/* Highest current that the trap check allows. */
static float monitor_limit(const laser_cfg_t *c)
{
    if (c->monitor == MONITOR_NOT_FITTED)
        return LASER_HW_MAX_MA;
    if (c->monitor == MONITOR_UNDECIDED || c->monitor_n == 0)
        return LASER_NO_BASE_MAX_MA;
    return fmaxf(LASER_NO_BASE_MAX_MA, c->monitor_ma[c->monitor_n - 1] + MONITOR_REACH_MA);
}

static float mode_limit(const laser_t *l, laser_mode_t mode)
{
    return mode == LASER_MODE_FOCUS  ? LASER_FOCUS_MAX_MA
           : mode == LASER_MODE_TEST ? LASER_HW_MAX_MA
                                     : l->cfg.limit_ma;
}

const char *laser_start(laser_t *l, laser_mode_t mode, float ma)
{
    if (!(ma >= LASER_MIN_MA))
        return "current must be at least 25 mA";
    if (ma > mode_limit(l, mode))
        return mode == LASER_MODE_FOCUS ? "focus allows 71 mA at most"
                                        : "above the current limit";
    if (l->start_request || l->stop_request)
        return "busy, try again";
    if (mode == LASER_MODE_NORMAL && ma > monitor_limit(&l->cfg))
        return laser_reason_text(l->cfg.monitor == MONITOR_UNDECIDED ? LASER_NO_TRAP_CHOICE
                                                                     : LASER_NO_TRAP_BASE);
    if (l->state != LASER_OFF && (l->state != LASER_ON || mode != l->mode))
        return "laser is busy: switch it off first";
    l->request_ma = ma;
    l->request_mode = mode;
    l->start_request = true;
    return NULL;
}

void laser_stop(laser_t *l) { l->stop_request = true; }
void laser_cover_interrupt(laser_t *l) { l->cover_dropped = true; }

static void go(laser_t *l, laser_state_t s)
{
    l->state = s;
    l->t = 0;
    l->trim_ma = 0;
    l->light = NAN;
    l->hold = HOLD_UNUSED;
}

static void off(laser_t *l, laser_reason_t why)
{
    l->reason = why;
    l->stops++;
    l->set_ma = 0;
    l->start_request = false;
    go(l, LASER_OFF);
}

static bool matches(float measured, float expected)
{
    return fabsf(measured - expected) <= MATCH_MA + MATCH_SHARE * expected;
}

/* Checks that hold in every state but OFF. Returns the fault, or
 * LASER_NOT_STARTED if there is none. */
static laser_reason_t common_checks(laser_t *l, const laser_in_t *in)
{
    if (l->mode == LASER_MODE_TEST) {
        if (!(in->temp_ratio > 0.97f)) /* not open: something is plugged in */
            return LASER_REAL_LASER;
    } else {
        if (isnan(l->temp_c))
            return LASER_TEMP_SENSOR;
        if (l->temp_c < LASER_TEMP_MIN_C || l->temp_c > LASER_TEMP_MAX_C)
            return LASER_TEMP_RANGE;
    }
    if (l->mode == LASER_MODE_NORMAL && !in->detector_alive)
        return LASER_DETECTOR;

    /* Two readings in a row, so that one bad conversion can't trip it. */
    l->high_ms = in->current_ma > mode_limit(l, l->mode) + OVER_MA ? l->high_ms + 1 : 0;
    if (l->high_ms >= 2 || !(in->current_ma > -1e6f))
        return LASER_CURRENT_HIGH;
    return LASER_NOT_STARTED;
}

static bool interlock_open(laser_t *l, const laser_in_t *in)
{
    return l->cover_dropped || !in->cover_ok;
}

static bool stray_fault(laser_t *l, const laser_in_t *in)
{
    if (l->mode != LASER_MODE_NORMAL)
        return false;
    l->stray_na = in->detector_na - l->dark_na;
    if (!(l->stray_na < STRAY_MAX_NA))
        return ++l->stray_ms >= STRAY_TRIP_MS;
    if (l->state != LASER_ON || l->t < STRAY_LEARN_MS) {
        l->fast_na = l->slow_na = l->stray_na;
        l->stray_ms = 0;
        return false;
    }
    l->fast_na += (l->stray_na - l->fast_na) / 100.0f;
    l->slow_na += (l->stray_na - l->slow_na) / 10000.0f;
    float allowed = fmaxf(STRAY_MIN_NA, STRAY_SHARE * fabsf(l->slow_na));
    l->stray_ms = fabsf(l->fast_na - l->slow_na) > allowed ? l->stray_ms + 1 : 0;

    float ref = l->cfg.stray_ref_na;
    l->stray_drifted = l->cfg.stray_ref_ma > 0 &&
                       fabsf(l->target_ma - l->cfg.stray_ref_ma) < 2.0f &&
                       fabsf(l->slow_na - ref) > fmaxf(STRAY_MIN_NA, STRAY_SHARE * ref);
    return l->stray_ms >= STRAY_TRIP_MS;
}

/* Once a signal has been stored, the trap must reflect between half and twice
 * the normal light, as judged from the measured current. */
static bool trap_fault(laser_t *l)
{
    const laser_cfg_t *c = &l->cfg;
    int n = c->monitor_n;
    if (l->mode != LASER_MODE_NORMAL || c->monitor != MONITOR_FITTED || n == 0 ||
        !l->jumper_known || (l->state == LASER_RAMP && l->t < TRAP_SETTLE_MS)) {
        l->trap_ms = 0;
        return false;
    }
    if (l->monitor_v + l->monitor_dark_v > MONITOR_TOP_V)
        return ++l->trap_ms >= TRAP_TRIP_MS;
    float ma = l->current_ma, low, high;
    if (n == 1) {
        /* One point gives no slope. Below it nothing can be said, above it
         * the light can only be stronger. */
        if (ma < c->monitor_ma[0] - 2.0f) {
            l->trap_ms = 0;
            return false;
        }
        low = c->monitor_v[0] * 0.5f;
        high = ma < c->monitor_ma[0] + 2.0f ? c->monitor_v[0] * 2.0f : INFINITY;
    } else {
        int i = 1;
        while (i < n - 1 && ma > c->monitor_ma[i])
            i++;
        float slope = (c->monitor_v[i] - c->monitor_v[i - 1]) /
                      (c->monitor_ma[i] - c->monitor_ma[i - 1]);
        float expected = c->monitor_v[i - 1] + slope * (ma - c->monitor_ma[i - 1]);
        if (expected < TRAP_USABLE * c->monitor_v[n - 1]) {
            l->trap_ms = 0;
            return false;
        }
        low = 0.5f * expected;
        high = 2.0f * expected;
    }
    l->trap_ms = l->monitor_v >= low && l->monitor_v <= high ? 0 : l->trap_ms + 1;
    return l->trap_ms >= TRAP_TRIP_MS;
}

static void state_off(laser_t *l, const laser_in_t *in)
{
    /* With LASER_EN low, COVER_MID is high only if both cover switches are
     * open. Seeing that proves that neither is stuck closed. */
    l->open_ms = in->cover_mid ? l->open_ms + 1 : 0;
    if (l->open_ms >= OPEN_MS)
        l->seen_open = true;
    if (!l->start_request)
        return;
    l->mode = l->request_mode;
    l->target_ma = l->request_ma;
    l->start_request = false;
    l->reason = LASER_NOT_STARTED;
    l->total_ms = 0;
    l->high_ms = l->wrong_ms = l->stray_ms = l->trap_ms = 0;
    l->jumper_known = l->jumper_on = l->stray_drifted = false;
    l->scale = 1;
    l->set_ma = 0;
    l->stray_na = 0;
    go(l, LASER_CHECK);
}

static void state_check(laser_t *l, const laser_in_t *in)
{
    if (l->t < SWITCH_SETTLE_MS)
        return;
    if (in->cover_ok) {
        off(l, LASER_LINE_STUCK);
    } else if (l->must_see_open && !in->cover_mid) {
        off(l, LASER_SWITCH_STUCK);
    } else if (in->cover_mid) {
        off(l, LASER_COVER_OPEN);
    } else if (in->current_ma > ZERO_MAX_MA) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (l->t >= CHECK_MS) {
        l->dark_na = in->detector_na;
        l->monitor_dark_v = in->monitor_v;
        l->cover_dropped = false;
        go(l, LASER_ARM);
    }
}

static void state_arm(laser_t *l, const laser_in_t *in)
{
    if (l->t < SWITCH_SETTLE_MS)
        return;
    if (interlock_open(l, in) || !in->cover_mid) {
        l->must_see_open = true;
        l->seen_open = false;
        off(l, LASER_INTERLOCK);
    } else if (in->current_ma > ZERO_MAX_MA) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (l->t >= ARM_MS) {
        l->set_ma = STEP_MA;
        go(l, LASER_RAMP);
    }
}

static void state_ramp(laser_t *l, const laser_in_t *in)
{
    if (l->t < STEP_MS)
        return;
    if (!l->jumper_known) {
        if (l->set_ma < LASER_MIN_MA)
            l->set_ma += STEP_MA;
        else {
            go(l, LASER_JUMPER);
            return;
        }
        l->t = 0;
        return;
    }
    if (!matches(in->current_ma, l->set_ma / l->scale)) {
        off(l, LASER_CURRENT_WRONG);
        return;
    }
    float goal = fminf(l->target_ma * l->scale, LASER_HW_MAX_MA);
    if (l->set_ma == goal) {
        l->wrong_ms = 0;
        go(l, LASER_ON);
        return;
    }
    l->set_ma = fminf(goal, l->set_ma + STEP_MA * l->scale);
    l->t = 0;
}

static void state_jumper(laser_t *l, const laser_in_t *in)
{
    if (!in->jp1_fresh) {
        if (l->t > JUMPER_TIMEOUT_MS)
            off(l, LASER_JUMPER_UNCLEAR);
        return;
    }
    /* With JP1 off the same setting gives less than half the current, and
     * leaves a voltage across R43. With JP1 on that voltage is zero. */
    float off_ma = l->set_ma / JUMPER_OFF_SCALE;
    float off_v = l->set_ma / MA_PER_V / 3.0f * R43 / (R26 + R43);
    bool on_by_current = fabsf(in->current_ma - l->set_ma) <= 4.0f;
    bool off_by_current = fabsf(in->current_ma - off_ma) <= 4.0f;
    bool on_by_voltage = in->jp1_v < 0.3f * off_v;
    bool off_by_voltage = in->jp1_v > 0.7f * off_v && in->jp1_v < 1.3f * off_v;
    if (!((on_by_current && on_by_voltage) || (off_by_current && off_by_voltage))) {
        /* A diode that carries no current at all also ends up here. */
        off(l, on_by_current || off_by_current ? LASER_JUMPER_UNCLEAR
                                               : LASER_CURRENT_WRONG);
        return;
    }
    l->jumper_on = on_by_current;
    l->scale = l->jumper_on ? 1.0f : JUMPER_OFF_SCALE;
    if (l->mode == LASER_MODE_FOCUS && l->jumper_on) {
        off(l, LASER_JUMPER_ON);
        return;
    }
    if (!l->jumper_on) {
        if (l->mode == LASER_MODE_NORMAL && l->target_ma > LASER_LOW_MAX_MA + 1) {
            off(l, LASER_JUMPER_OFF);
            return;
        }
        l->target_ma = fminf(l->target_ma, LASER_HW_MAX_MA / JUMPER_OFF_SCALE);
    }
    l->jumper_known = true;
    go(l, LASER_RAMP);
}

/* The stored trap signal for a current, or 0 if there is none. Only between
 * stored points: beyond them it would be a guess. */
static float stored_signal(const laser_cfg_t *c, float ma)
{
    int n = c->monitor_n;
    for (int i = 0; i < n; i++)
        if (fabsf(c->monitor_ma[i] - ma) < 0.5f)
            return c->monitor_v[i];
    for (int i = 1; i < n; i++)
        if (ma > c->monitor_ma[i - 1] && ma < c->monitor_ma[i])
            return c->monitor_v[i - 1] + (c->monitor_v[i] - c->monitor_v[i - 1]) *
                                             (ma - c->monitor_ma[i - 1]) /
                                             (c->monitor_ma[i] - c->monitor_ma[i - 1]);
    return 0;
}

/* Trim the current slowly so that the trap signal stays at its stored value.
 * The signal can also change because of dust or a loose photodiode, and more
 * current would then be wrong. So the trim is small, stays below the current
 * limit and the highest stored current, and is taken back when the signal can't be believed. */
static void hold_light(laser_t *l)
{
    const laser_cfg_t *c = &l->cfg;
    float want = stored_signal(c, l->target_ma), trim = l->trim_ma;
    if (l->mode != LASER_MODE_NORMAL || c->monitor != MONITOR_FITTED || !c->hold_light ||
        !(want >= MONITOR_MIN_V)) {
        l->hold = HOLD_UNUSED;
        l->light = NAN;
        l->trim_ma = 0;
        return;
    }
    if (l->hold == HOLD_UNUSED) /* just begun: no average yet */
        l->light_v = l->monitor_v;
    l->light_v += (l->monitor_v - l->light_v) / 1000.0f;
    l->light = l->light_v / want;
    if (l->t < HOLD_START_MS) {
        l->hold = HOLD_ADJUSTING;
        return;
    }
    const float step = HOLD_RATE / 1000.0f;
    if (!(l->light > HOLD_LOW && l->light < HOLD_HIGH) ||
        !(l->monitor_v > HOLD_LOW * want && l->monitor_v < HOLD_HIGH * want) ||
        l->monitor_v + l->monitor_dark_v > MONITOR_TOP_V) {
        l->hold = HOLD_ODD;
        l->trim_ma = trim > 0 ? fmaxf(0, trim - step) : trim;
        return;
    }
    float error = 1.0f - l->light;
    /* Never above the highest stored current: up to there a person has checked
     * the instrument for leaking light. */
    float checked = c->monitor_ma[c->monitor_n - 1];
    float top = fminf(l->target_ma + HOLD_UP_MA, fminf(c->limit_ma, checked));
    if (!l->jumper_on)
        top = fminf(top, LASER_HW_MAX_MA / JUMPER_OFF_SCALE);
    float up = fmaxf(0, top - l->target_ma);
    float down = -fminf(HOLD_DOWN_MA, l->target_ma - LASER_MIN_MA);
    trim += fmaxf(-step, fminf(step, HOLD_GAIN / 1000.0f * error));
    l->hold = fabsf(error) < HOLD_NEAR                                ? HOLD_STEADY
              : (error > 0 && trim >= up) || (error < 0 && trim <= down) ? HOLD_AT_LIMIT
                                                                      : HOLD_ADJUSTING;
    l->trim_ma = fmaxf(down, fminf(up, trim));
}

static void state_on(laser_t *l, const laser_in_t *in)
{
    l->wrong_ms = matches(in->current_ma, l->set_ma / l->scale) ? 0 : l->wrong_ms + 1;
    if (l->wrong_ms >= WRONG_MS) {
        off(l, LASER_CURRENT_WRONG);
        return;
    }
    if (!l->start_request) {
        hold_light(l);
        l->set_ma = fminf((l->target_ma + l->trim_ma) * l->scale, LASER_HW_MAX_MA);
        return;
    }
    l->start_request = false;
    if (!l->jumper_on && l->request_ma > LASER_LOW_MAX_MA + 1) {
        off(l, LASER_JUMPER_OFF);
        return;
    }
    l->target_ma = l->jumper_on ? l->request_ma
                                : fminf(l->request_ma, LASER_HW_MAX_MA / JUMPER_OFF_SCALE);
    l->set_ma = fminf(l->set_ma, l->target_ma * l->scale);
    go(l, LASER_RAMP);
}

void laser_tick(laser_t *l, const laser_in_t *in, laser_out_t *out)
{
    l->temp_c = ntc_celsius(in->temp_ratio);
    l->current_ma = in->current_ma;
    l->monitor_v = l->state >= LASER_ARM ? in->monitor_v - l->monitor_dark_v : 0;
    l->t++;

    if (l->stop_request) {
        l->stop_request = false;
        l->start_request = false;
        if (l->state != LASER_OFF)
            off(l, LASER_STOPPED);
    }
    if (l->state != LASER_OFF) {
        laser_reason_t fault = common_checks(l, in);
        l->total_ms++;
        if (fault != LASER_NOT_STARTED) {
            off(l, fault);
        } else if (l->state >= LASER_RAMP && interlock_open(l, in)) {
            l->must_see_open = true;
            l->seen_open = false;
            off(l, LASER_INTERLOCK);
        } else if (l->state >= LASER_RAMP && stray_fault(l, in)) {
            off(l, LASER_STRAY_LIGHT);
        } else if (l->state >= LASER_RAMP && trap_fault(l)) {
            off(l, LASER_TRAP);
        } else if ((l->mode == LASER_MODE_FOCUS && l->total_ms >= LASER_FOCUS_MS) ||
                   (l->mode == LASER_MODE_TEST && l->total_ms >= LASER_TEST_MS)) {
            off(l, LASER_TIME_UP);
        }
    }

    switch (l->state) {
    case LASER_OFF: state_off(l, in); break;
    case LASER_CHECK: state_check(l, in); break;
    case LASER_ARM: state_arm(l, in); break;
    case LASER_RAMP: state_ramp(l, in); break;
    case LASER_JUMPER: state_jumper(l, in); break;
    case LASER_ON: state_on(l, in); break;
    }

    out->enable = l->state >= LASER_ARM;
    out->set_connected = l->state >= LASER_RAMP && l->set_ma > 0;
    out->set_v = l->set_ma / MA_PER_V;
    out->want_jp1 = l->state == LASER_JUMPER;
}
