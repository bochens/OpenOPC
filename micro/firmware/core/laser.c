#include "laser.h"
#include "sensors.h"
#include <math.h>
#include <string.h>

/* Driver: the setting is divided by 3 (R21, R22), then sets
 * V / (R26 [+ R43]) x R27 / R30. */
#define R26 732.0f
#define R43 820.0f
#define R30 4.3f
#define MA_PER_V (1000.0f / 3.0f / R26 * 100.0f / R30) /* JP1 on */
#define JUMPER_OFF_SCALE ((R26 + R43) / R26)

#define CHECK_MS 300u         /* the detector's level needs this to fall to dark */
#define SWITCH_SETTLE_MS 5u
#define ARM_MS 50u
#define LOOP_LINE_MS 3u
#define STEP_MA 1.0f
#define FIRST_MA 2.0f
#define JUMPER_AT_MA 6.0f     /* setting at which JP1 is looked at */
#define JUMPER_MATCH_MA 1.0f
#define JUMPER_TIMEOUT_MS 500u
#define STEP_MS 176u          /* the setting settles with a 31 ms time constant */
#define AVERAGE_MS 16u        /* the last ones of a step give its light */
#define OPEN_MS 20u
#define ZERO_MAX_MA 1.0f
#define OVER_MA 1.0f
#define MATCH_MA 1.0f
#define MATCH_SHARE 0.05f
#define WRONG_MS 50u
#define TEST_LIGHT_V 0.02f
#define STRAY_LEARN_MS 500u
#define STRAY_TRIP_MS 30u
#define STRAY_SHARE 0.30f
#define STRAY_MIN_NA 15.0f
#define STRAY_MAX_NA 300.0f   /* expected: 1 to 60 nA */
#define FIT_FROM_V 0.02f      /* below it the diode may only glow */
#define FIT_STRAIGHT 0.06f    /* points may lie this far off the line, share of its rise */
#define SLOPE_LOW 0.6f        /* against the stored slope */
#define SLOPE_HIGH 1.6f
#define BRIGHT 1.3f
#define BRIGHT_V 3.1f         /* the converter ends at 3.3 V */
#define BRIGHT_MS 5u
#define JUMP 0.25f
#define JUMP_MS 30u
#define LEAST_LIGHT 0.5f
#define NO_LIGHT_MS 30u
#define NO_LIGHT_MA 3.0f      /* this far above the threshold there must be light */
#define NO_THRESHOLD_MA 28.0f /* setup stops here if it found no threshold */
#define LIGHT_START_MS 1000u
#define HOLD_GAIN 4.0f        /* mA/s for a light error of 100% */
#define HOLD_RATE 0.2f        /* mA/s at most */
#define HOLD_NEAR 0.02f

static const char *const reasons[] = {
    [LASER_NOT_STARTED] = "not started",
    [LASER_STOPPED] = "stopped by command",
    [LASER_TIME_UP] = "time limit reached",
    [LASER_COVER_OPEN] = "cover is open",
    [LASER_LOOP_OPEN] = "the host's loop is open: pins 7 and 8 of its plug",
    [LASER_LOOP_LINE] = "the board can't read the host's loop: a line is broken",
    [LASER_INTERLOCK] = "a switch opened: cover or light trap",
    [LASER_SWITCH_STUCK] = "the cover switches must be seen open first: take the cover off and put it back. If this stays, a switch is stuck: replace it",
    [LASER_LINE_STUCK] = "a safety line is high while the laser is disabled: wiring fault",
    [LASER_CURRENT_AT_ZERO] = "current flows with the setting at zero",
    [LASER_CURRENT_HIGH] = "current above the limit",
    [LASER_CURRENT_WRONG] = "current does not match the setting: is the laser connected?",
    [LASER_JUMPER_UNCLEAR] = "can't tell if jumper JP1 is fitted",
    [LASER_JUMPER_OFF] = "jumper JP1 is off, which allows only 16 mA",
    [LASER_JUMPER_ON] = "remove jumper JP1 for focusing",
    [LASER_REAL_LASER] = "this is a laser, not a resistor",
    [LASER_TEMP_SENSOR] = "laser thermistor open or shorted",
    [LASER_TEMP_RANGE] = "laser holder colder than -5 C or warmer than 55 C",
    [LASER_STRAY_LIGHT] = "stray light changed suddenly or is too high",
    [LASER_STRAY_START] = "stray light is far above its stored value: is something in the inlet?",
    [LASER_DETECTOR] = "no samples from the detector",
    [LASER_TOO_BRIGHT] = "laser is too bright",
    [LASER_LIGHT_JUMPED] = "the light in the trap changed suddenly",
    [LASER_LIGHT_WRONG] = "the light in the trap grows with the current in a new way: check laser, trap and photodiode, then store it again",
    [LASER_NO_LIGHT] = "far too little light in the trap: beam blocked, laser worn out or too warm, or the photodiode on J12 is not connected",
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
    static const char *const t[] = {"not used", "adjusting", "steady", "at its limit"};
    return t[h];
}

float laser_limit_ma(const laser_cfg_t *c)
{
    return c->ref_ma > 0 ? fminf(c->ref_ma, LASER_TOP_MA) : LASER_TOP_MA;
}

bool laser_cfg_ok(const laser_cfg_t *c)
{
    if (c->ref_ma == 0)
        return true;
    float above = c->ref_ma - c->threshold_ma;
    return c->ref_ma > LASER_MIN_MA && c->ref_ma <= LASER_TOP_MA &&
           c->threshold_ma >= LASER_THRESHOLD_MIN_MA && c->threshold_ma <= LASER_THRESHOLD_MAX_MA &&
           above >= LASER_ABOVE_LEAST_MA && above <= LASER_ABOVE_MAX_MA &&
           c->light_v >= LIGHT_MIN_V && c->light_v <= LIGHT_MAX_V && c->slope > 0 && c->slope < 1 &&
           c->ref_c >= LASER_TEMP_MIN_C && c->ref_c <= LASER_TEMP_MAX_C &&
           fabsf(c->stray_na) < STRAY_MAX_NA;
}

const char *laser_store(const laser_t *l, laser_cfg_t *c)
{
    if (l->state != LASER_ON || l->mode != LASER_MODE_SETUP || l->t < 5000)
        return "needs: laser setup MA, on for 5 s or more";
    if (isnan(l->threshold_ma))
        return "no laser light yet, or not in a straight line: go higher, 1 mA at a time";
    if (!(l->threshold_ma >= LASER_THRESHOLD_MIN_MA && l->threshold_ma <= LASER_THRESHOLD_MAX_MA))
        return "laser light should start between 5 and 22 mA: don't use this laser";
    float above = l->set_ma - l->threshold_ma;
    if (!(above >= LASER_ABOVE_LEAST_MA && above <= LASER_ABOVE_MAX_MA))
        return "choose a current 10 mA above laser_threshold_ma (8.5 to 10.5)";
    if (!(l->monitor_v >= LIGHT_MIN_V && l->monitor_v <= LIGHT_MAX_V))
        return "the trap's photodiode should give 0.1 to 2.4 V here: check it, or turn the laser in its holder";
    laser_cfg_t s = {.ref_ma = l->set_ma, .ref_c = l->temp_c, .threshold_ma = l->threshold_ma,
                     .light_v = l->monitor_v, .slope = l->slope, .stray_na = l->slow_na};
    if (!laser_cfg_ok(&s))
        return "these values don't fit together: start again";
    *c = s;
    return NULL;
}

void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open)
{
    memset(l, 0, sizeof *l);
    l->cfg = *cfg;
    l->temp_c = l->light = l->threshold_ma = l->slope = NAN;
    l->scale = 1;
    l->must_see_open = must_see_open;
}

static float mode_limit(const laser_t *l, laser_mode_t mode)
{
    return mode == LASER_MODE_FOCUS  ? LASER_LOW_MAX_MA - 0.5f
           : mode == LASER_MODE_TEST ? LASER_TOP_MA
                                     : laser_limit_ma(&l->cfg);
}

const char *laser_start(laser_t *l, laser_mode_t mode, float ma)
{
    if (mode == LASER_MODE_NORMAL) {
        if (!(l->cfg.ref_ma > 0))
            return "no light stored yet: see laser setup";
        ma = l->cfg.ref_ma;
    }
    if (!(ma >= LASER_MIN_MA))
        return "current must be at least 6 mA";
    if (!(ma <= mode_limit(l, mode)))
        return mode == LASER_MODE_FOCUS ? "focus allows 16 mA at most"
               : mode == LASER_MODE_SETUP && l->cfg.ref_ma > 0
                   ? "above the stored current. To find a new one: laser clear"
                   : "above the current limit";
    if (l->start_request || l->stop_request)
        return "busy, try again";
    if (l->state != LASER_OFF && (l->state != LASER_ON || mode != LASER_MODE_SETUP || l->mode != mode))
        return "laser is busy: switch it off first";
    l->request_ma = ma;
    l->request_mode = mode;
    l->start_request = true;
    return NULL;
}

void laser_stop(laser_t *l) { l->stop_request = true; }
void laser_cover_interrupt(laser_t *l, bool loop)
{
    if (!l->cover_dropped) /* later ones come from dropping LASER_EN */
        l->loop_fell = loop;
    l->cover_dropped = true;
}

static void go(laser_t *l, laser_state_t s)
{
    l->state = s;
    l->t = 0;
    l->step_sum = 0;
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

/* A switch opened, or was open at the start. It may be the only one that did,
 * so they must be seen open before the laser may start again. */
static void off_interlock(laser_t *l)
{
    if (l->cover_dropped && l->loop_fell) { /* that says nothing about the switches */
        off(l, LASER_LOOP_OPEN);
        return;
    }
    l->must_see_open = true;
    l->seen_open = false;
    off(l, LASER_INTERLOCK);
}

/* LOOP_OK stuck low. An opened switch would then look like the loop, so this
 * also asks for the cover. The next start checks the line again. */
static void off_loop_line(laser_t *l)
{
    off_interlock(l);
    l->reason = LASER_LOOP_LINE;
}

static bool matches(float measured, float expected)
{
    return fabsf(measured - expected) <= MATCH_MA + MATCH_SHARE * expected;
}

static bool interlock_open(const laser_t *l, const laser_in_t *in)
{
    return l->cover_dropped || !in->cover_ok;
}

/* ---- faults ---- */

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
    if ((l->mode == LASER_MODE_NORMAL || l->mode == LASER_MODE_SETUP) && !in->detector_alive)
        return LASER_DETECTOR;
    /* Two readings in a row, so that one bad conversion can't trip it. */
    l->high_ms = in->current_ma <= mode_limit(l, l->mode) + OVER_MA ? 0 : l->high_ms + 1;
    if (l->high_ms >= 2 || !(in->current_ma > -1e6f))
        return LASER_CURRENT_HIGH;
    return LASER_NOT_STARTED;
}

/* Something white in the inlet, or a part that moved, could send light out of
 * the box. Both light up the detector. */
static laser_reason_t stray_fault(laser_t *l, const laser_in_t *in)
{
    if (l->mode != LASER_MODE_NORMAL && l->mode != LASER_MODE_SETUP)
        return LASER_NOT_STARTED;
    l->stray_na = in->detector_na - l->dark_na;
    bool bad = !(l->stray_na < STRAY_MAX_NA);
    if (l->state != LASER_ON || l->t < STRAY_LEARN_MS) {
        l->slow_na = l->stray_na;
    } else {
        l->slow_na += (l->stray_na - l->slow_na) / 10000.0f;
        bad |= fabsf(l->stray_na - l->slow_na) >
               fmaxf(STRAY_MIN_NA, STRAY_SHARE * fabsf(l->slow_na));
        if (l->mode == LASER_MODE_NORMAL) {
            float ref = l->cfg.stray_na;
            if (l->slow_na > 2 * ref + STRAY_MIN_NA)
                return LASER_STRAY_START;
            l->stray_drifted = l->hold == HOLD_STEADY &&
                               fabsf(l->slow_na - ref) > fmaxf(STRAY_MIN_NA, STRAY_SHARE * ref);
        }
    }
    l->stray_ms = bad ? l->stray_ms + 1 : 0;
    return l->stray_ms >= STRAY_TRIP_MS ? LASER_STRAY_LIGHT : LASER_NOT_STARTED;
}

/* The trap's photodiode: too much light, too little, or a sudden change.
 * Warmth changes the light slowly, so a jump means a fault. */
static laser_reason_t light_fault(laser_t *l)
{
    if (l->mode == LASER_MODE_FOCUS)
        return LASER_NOT_STARTED;
    if (l->mode == LASER_MODE_TEST) {
        l->bright_ms = l->monitor_v < TEST_LIGHT_V ? 0 : l->bright_ms + 1;
        return l->bright_ms < BRIGHT_MS ? LASER_NOT_STARTED : LASER_REAL_LASER;
    }
    const laser_cfg_t *c = &l->cfg;
    bool normal = l->mode == LASER_MODE_NORMAL;
    bool bright = !(l->monitor_v < (normal ? BRIGHT * c->light_v : BRIGHT_V)) ||
                  (!normal && l->set_ma > l->threshold_ma + LASER_ABOVE_MAX_MA);
    l->bright_ms = bright ? l->bright_ms + 1 : 0;
    if (l->bright_ms >= BRIGHT_MS)
        return LASER_TOO_BRIGHT;

    /* A weak signal may pass the next check without ever showing a threshold. */
    if (!normal && l->set_ma > NO_THRESHOLD_MA && isnan(l->threshold_ma))
        return LASER_LIGHT_WRONG;

    /* Light must be there once the current is well above the threshold, and at
     * least half of the stored light once the laser is on. Before that only a
     * missing reading counts: with no light, noise can keep the signal just
     * below its dark reading for a long time. */
    float least = -INFINITY;
    if (normal && l->state == LASER_ON)
        least = LEAST_LIGHT * c->light_v;
    else if (l->set_ma > LASER_THRESHOLD_MAX_MA + NO_LIGHT_MA && l->t >= STEP_MS - NO_LIGHT_MS - 10)
        least = FIT_FROM_V;
    l->dark_ms = l->monitor_v >= least ? 0 : l->dark_ms + 1;
    if (l->dark_ms >= NO_LIGHT_MS)
        return LASER_NO_LIGHT;

    if (!normal || l->state != LASER_ON || l->t < LIGHT_START_MS) {
        l->light_slow_v = l->monitor_v;
        l->jump_ms = 0;
        return LASER_NOT_STARTED;
    }
    l->light_slow_v += (l->monitor_v - l->light_slow_v) / 10000.0f;
    bool jumped = fabsf(l->monitor_v - l->light_slow_v) > JUMP * l->light_slow_v;
    l->jump_ms = jumped ? l->jump_ms + 1 : 0;
    return l->jump_ms >= JUMP_MS ? LASER_LIGHT_JUMPED : LASER_NOT_STARTED;
}

static laser_reason_t running_fault(laser_t *l, const laser_in_t *in)
{
    laser_reason_t r = light_fault(l);
    if (r == LASER_NOT_STARTED)
        r = stray_fault(l, in);
    if (r != LASER_NOT_STARTED)
        return r;
    if ((l->mode == LASER_MODE_FOCUS && l->total_ms >= LASER_FOCUS_MS) ||
        (l->mode == LASER_MODE_TEST && l->total_ms >= LASER_TEST_MS))
        return LASER_TIME_UP;
    return LASER_NOT_STARTED;
}

/* ---- states ---- */

static void state_off(laser_t *l, const laser_in_t *in)
{
    /* With LASER_EN low, COVER_MID is high only if the rear switch and one
     * more are open. Taking the cover off opens front and rear. With the
     * host's loop open, the rear switch alone would do. But then LOOP_OK is
     * high as well, through the closed front switch. */
    l->open_ms = in->cover_mid && !in->loop_ok ? l->open_ms + 1 : 0;
    if (l->open_ms >= OPEN_MS)
        l->seen_open = true;
    if (!l->start_request)
        return;
    l->mode = l->request_mode;
    l->target_ma = l->request_ma;
    l->start_request = false;
    l->reason = LASER_NOT_STARTED;
    l->total_ms = 0;
    l->high_ms = l->wrong_ms = l->stray_ms = l->bright_ms = l->jump_ms = l->dark_ms = 0;
    l->jumper_known = l->jumper_on = l->stray_drifted = false;
    l->scale = 1;
    l->n = 0;
    l->threshold_ma = l->slope = NAN;
    l->set_ma = 0;
    l->stray_na = 0;
    go(l, LASER_CHECK);
}

static void state_check(laser_t *l, const laser_in_t *in)
{
    if (l->t < SWITCH_SETTLE_MS)
        return;
    if (in->cover_ok || (in->loop_ok && !in->cover_mid)) {
        off(l, LASER_LINE_STUCK);
    } else if (l->must_see_open && !in->cover_mid) {
        off(l, LASER_SWITCH_STUCK);
    } else if (in->cover_mid) {
        off(l, LASER_COVER_OPEN);
    } else if (!(in->current_ma < ZERO_MAX_MA)) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (l->t >= CHECK_MS) {
        l->dark_na = in->detector_na;
        l->monitor_dark_v = in->monitor_v;
        l->cover_dropped = l->loop_fell = false;
        go(l, LASER_ARM);
    }
}

static void state_arm(laser_t *l, const laser_in_t *in)
{
    if (l->t < SWITCH_SETTLE_MS)
        return;
    if (!l->cover_dropped && !in->loop_ok) {
        if (in->cover_ok)
            off_loop_line(l);
        else
            off(l, LASER_LOOP_OPEN);
    } else if (interlock_open(l, in) || !in->cover_mid) {
        off_interlock(l);
    } else if (!(in->current_ma < ZERO_MAX_MA)) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (l->t >= ARM_MS) {
        l->set_ma = FIRST_MA;
        go(l, LASER_RAMP);
    }
}

/* Above the threshold the light grows in a straight line with the current.
 * Fit it through the last steps, and find where it would begin. Points on both
 * sides of the threshold make no straight line, and the weak glow below it
 * would begin near 0 mA. */
static void fit(laser_t *l, float ma, float v)
{
    if (v < FIT_FROM_V)
        return;
    if (l->n == FIT_POINTS) {
        memmove(l->x, l->x + 1, sizeof l->x - sizeof l->x[0]);
        memmove(l->y, l->y + 1, sizeof l->y - sizeof l->y[0]);
        l->n--;
    }
    l->x[l->n] = ma;
    l->y[l->n++] = v;
    if (l->n < FIT_POINTS)
        return;
    float mx = 0, my = 0, xx = 0, xy = 0;
    for (int i = 0; i < FIT_POINTS; i++) {
        mx += l->x[i] / FIT_POINTS;
        my += l->y[i] / FIT_POINTS;
    }
    for (int i = 0; i < FIT_POINTS; i++) {
        xx += (l->x[i] - mx) * (l->x[i] - mx);
        xy += (l->x[i] - mx) * (l->y[i] - my);
    }
    float slope = xy / xx, begin = mx - my / slope;
    float rise = slope * (l->x[FIT_POINTS - 1] - l->x[0]);
    if (!(xx > 0.5f && slope > 0 && begin > LASER_THRESHOLD_MIN_MA - 0.5f))
        return;
    for (int i = 0; i < FIT_POINTS; i++)
        if (!(fabsf(l->y[i] - my - slope * (l->x[i] - mx)) < FIT_STRAIGHT * rise))
            return;
    l->slope = slope;
    l->threshold_ma = begin;
}

static void state_ramp(laser_t *l, const laser_in_t *in)
{
    if (l->t > STEP_MS - AVERAGE_MS)
        l->step_sum += l->monitor_v;
    if (l->t < STEP_MS)
        return;
    float light = l->step_sum / AVERAGE_MS;
    l->step_sum = 0;
    if (!l->jumper_known) {
        if (l->set_ma < JUMPER_AT_MA)
            l->set_ma += STEP_MA;
        else {
            go(l, LASER_JUMPER);
            return;
        }
        l->t = 0;
        return;
    }
    if (!matches(in->current_ma, l->set_ma)) {
        off(l, LASER_CURRENT_WRONG);
        return;
    }
    fit(l, in->current_ma, light);
    bool normal = l->mode == LASER_MODE_NORMAL;
    float want = l->cfg.light_v;
    float step = light < FIT_FROM_V ? STEP_MA : STEP_MA / 2;
    bool bright = normal && light >= want;
    if (!bright && l->set_ma < l->target_ma) {
        l->set_ma = fminf(l->target_ma, l->set_ma + step);
        l->t = 0;
        return;
    }
    l->wrong_ms = 0;
    if (normal && light < LEAST_LIGHT * want)
        off(l, LASER_NO_LIGHT);
    else if (normal && !(l->slope > SLOPE_LOW * l->cfg.slope && l->slope < SLOPE_HIGH * l->cfg.slope))
        off(l, LASER_LIGHT_WRONG); /* also if no straight line was found */
    else
        go(l, LASER_ON);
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
    bool on_by_current = fabsf(in->current_ma - l->set_ma) <= JUMPER_MATCH_MA;
    bool off_by_current = fabsf(in->current_ma - off_ma) <= JUMPER_MATCH_MA;
    bool on_by_voltage = in->jp1_v < 0.3f * off_v;
    bool off_by_voltage = in->jp1_v > 0.7f * off_v && in->jp1_v < 1.3f * off_v;
    if (!((on_by_current && on_by_voltage) || (off_by_current && off_by_voltage))) {
        /* A diode that carries no current at all also ends up here. */
        off(l, on_by_current || off_by_current ? LASER_JUMPER_UNCLEAR
                                               : LASER_CURRENT_WRONG);
        return;
    }
    l->jumper_on = on_by_current;
    if (l->mode == LASER_MODE_FOCUS && l->jumper_on) {
        off(l, LASER_JUMPER_ON);
        return;
    }
    if (l->mode != LASER_MODE_FOCUS && !l->jumper_on &&
        l->target_ma > LASER_LOW_MAX_MA - 0.5f) {
        off(l, LASER_JUMPER_OFF);
        return;
    }
    if (!l->jumper_on) { /* the same setting now means less current */
        l->scale = JUMPER_OFF_SCALE;
        l->set_ma /= JUMPER_OFF_SCALE;
    }
    l->jumper_known = true;
    go(l, LASER_RAMP);
}

/* Move the current slowly so that the light in the trap stays at its stored
 * value. It never goes above the stored current: up to there a person has
 * checked the instrument. So a hot laser gets dimmer, and the sizes are
 * corrected for that instead. */
static void hold_light(laser_t *l)
{
    const laser_cfg_t *c = &l->cfg;
    if (l->hold == HOLD_UNUSED) /* just begun: no average yet */
        l->light_v = l->monitor_v;
    l->light_v += (l->monitor_v - l->light_v) / 1000.0f;
    l->light = l->light_v / c->light_v;
    if (l->t < LIGHT_START_MS) {
        l->hold = HOLD_ADJUSTING;
        return;
    }
    /* A reading that jumped is on its way to switching the laser off. */
    if (l->jump_ms || l->dark_ms || l->bright_ms)
        return;
    const float step = HOLD_RATE / 1000.0f;
    float error = 1.0f - l->light, limit = laser_limit_ma(c);
    float set = l->set_ma + fmaxf(-step, fminf(step, HOLD_GAIN / 1000.0f * error));
    l->hold = fabsf(error) < HOLD_NEAR    ? HOLD_STEADY
              : error > 0 && set >= limit ? HOLD_AT_LIMIT
                                          : HOLD_ADJUSTING;
    l->set_ma = fmaxf(LASER_MIN_MA, fminf(limit, set));
}

static void state_on(laser_t *l, const laser_in_t *in)
{
    l->wrong_ms = matches(in->current_ma, l->set_ma) ? 0 : l->wrong_ms + 1;
    if (l->wrong_ms >= WRONG_MS) {
        off(l, LASER_CURRENT_WRONG);
    } else if (l->mode == LASER_MODE_NORMAL) {
        hold_light(l);
    } else if (l->start_request) {
        l->start_request = false;
        l->target_ma = l->request_ma;
        if (!l->jumper_on && l->target_ma > LASER_LOW_MAX_MA - 0.5f) {
            off(l, LASER_JUMPER_OFF);
            return;
        }
        l->set_ma = fminf(l->set_ma, l->target_ma);
        go(l, LASER_RAMP);
    }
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
        l->total_ms++;
        l->loop_ms = l->state >= LASER_RAMP && in->cover_ok && !in->loop_ok ? l->loop_ms + 1 : 0;
        laser_reason_t fault = common_checks(l, in);
        if (l->state >= LASER_RAMP && interlock_open(l, in))
            off_interlock(l); /* first: it must be remembered */
        else if (l->loop_ms >= LOOP_LINE_MS)
            off_loop_line(l);
        else if (fault == LASER_NOT_STARTED && l->state >= LASER_RAMP)
            fault = running_fault(l, in);
        if (l->state != LASER_OFF && fault != LASER_NOT_STARTED)
            off(l, fault);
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
    out->set_v = l->set_ma * l->scale / MA_PER_V;
    out->want_jp1 = l->state == LASER_JUMPER;
}
