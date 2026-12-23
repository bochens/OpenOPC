#include "laser.h"
#include <math.h>
#include <string.h>

/* Driver: the setting is divided by 3 (R29, R30). That voltage across R35 (and
 * R36) sets a current through R34, and the laser's current through R40 makes
 * the same voltage drop as that current does in R34. */
#define R34 100.0f
#define R40 3.3f
#define SET_FULL_V 3.3f

#define CHECK_MS 300u         /* the detector's level needs this to fall to dark */
#define LET_GO_MS 4u          /* 330 kohm has to charge the wire of the loop */
#define LOOK_EVERY_MS 50u     /* how often the switches are read while off */
#define SETTLE_MS 5u
#define ARM_MS 50u
#define STEP_MA 1.0f
#define FIRST_MA 2.0f
#define STEP_MS 160u          /* the setting settles with a 31 ms time constant */
#define SUPPLY_OFF_V 0.3f
#define SUPPLY_ON_V 4.0f
#define SUPPLY_HIGH_V 5.8f
#define ZERO_MAX_MA 1.0f
#define OVER_MA 1.5f
#define MATCH_MA 1.0f
#define MATCH_SHARE 0.05f
#define WRONG_MS 50u
#define FOCUS_LEAST_MA 2.0f   /* the focus gauge's resistors allow about 6 */
#define TEST_LIGHT_V 0.05f
#define STRAY_LEARN_MS 500u
#define STRAY_TRIP_MS 30u
#define STRAY_SHARE 0.30f
#define STRAY_MIN_NA 15.0f
#define STRAY_MAX_NA 200.0f   /* calculated: 29 nA. 84 nA for a dusty module */
#define FIT_FROM_V 0.15f      /* below it the laser only glows */
#define FIT_POINTS 3
#define SLOPE_LOW 0.65f       /* against the stored slope. Warmth costs some 20% */
#define SLOPE_HIGH 1.5f
#define BRIGHT 1.3f
#define BRIGHT_V 3.0f         /* nothing stored yet: at most about 10 mW */
#define BRIGHT_MS 5u
#define JUMP 0.25f
#define JUMP_MS 30u
#define LEAST_LIGHT 0.5f
#define NO_LIGHT_V 0.1f
#define NO_LIGHT_MA 3.0f      /* this far above the threshold there must be light */
#define LIGHT_START_MS 1000u
#define HOLD_GAIN 2.0f        /* mA/s for a light error of 100% */
#define HOLD_RATE 0.2f        /* mA/s at most */
#define HOLD_NEAR 0.02f
#define WARM_MS 100u

static const char *const reasons[] = {
    [LASER_NOT_STARTED] = "not started",
    [LASER_STOPPED] = "stopped by command",
    [LASER_TIME_UP] = "time limit reached",
    [LASER_LID_OPEN] = "lid is open",
    [LASER_LOOP_OPEN] = "loop on pins 7 and 8 is open",
    [LASER_INTERLOCK] = "lid or loop opened",
    [LASER_SWITCH_STUCK] = "both lid switches must be seen open first: open and close the lid. If this stays, a switch is stuck: replace it",
    [LASER_LINE_STUCK] = "the switch lines read what they can't: wiring fault",
    [LASER_SUPPLY_STUCK] = "the laser's 5 V stays on while it is disabled: do not use this board",
    [LASER_SUPPLY_MISSING] = "no 5 V for the laser",
    [LASER_CURRENT_AT_ZERO] = "current flows with the setting at zero",
    [LASER_CURRENT_HIGH] = "current above the limit",
    [LASER_CURRENT_WRONG] = "current does not match the setting: check the laser and laser_ohm",
    [LASER_REAL_LASER] = "this is a laser, not a resistor",
    [LASER_TOO_WARM] = "too warm: above 60 C",
    [LASER_STRAY_LIGHT] = "stray light changed suddenly or is too high",
    [LASER_STRAY_START] = "stray light is far above its stored value: is something in the inlet?",
    [LASER_DETECTOR] = "no samples from the detector",
    [LASER_TOO_BRIGHT] = "laser is too bright",
    [LASER_LIGHT_JUMPED] = "the laser's light changed suddenly",
    [LASER_LIGHT_WRONG] = "the laser's light grows with the current in a new way: check the laser, then store it again",
    [LASER_NO_LIGHT] = "far too little light for this current: too warm, the laser is worn out, or its photodiode is not connected",
};
_Static_assert(sizeof reasons / sizeof reasons[0] == LASER_REASONS, "reason text missing");

const char *laser_reason_text(laser_reason_t r) { return reasons[r]; }

const char *laser_state_text(laser_state_t s)
{
    static const char *const t[] = {"off", "checking", "checking", "rising", "on"};
    return t[s];
}

const char *laser_hold_text(hold_t h)
{
    static const char *const t[] = {"not used", "adjusting", "steady", "at its limit"};
    return t[h];
}

static float ma_per_v(float ohm) { return 1000.0f / 3.0f / ohm * R34 / R40; }

float laser_hardware_ma(float ohm) { return SET_FULL_V * ma_per_v(ohm); }

float laser_limit_ma(const laser_cfg_t *c)
{
    float most = fminf(laser_hardware_ma(c->ohm), LASER_TOP_MA);
    return c->ref_ma > 0 ? fminf(most, c->ref_ma + LASER_WARM_MA) : most;
}

float laser_limit_at_ma(const laser_cfg_t *c, float temp_c)
{
    float warmer = fmaxf(0, temp_c - c->ref_c);
    return fminf(laser_limit_ma(c), c->ref_ma + LASER_SPARE_MA + LASER_MA_PER_C * warmer);
}

bool laser_cfg_ok(const laser_cfg_t *c)
{
    if (!(c->ohm >= LASER_R_MIN && c->ohm <= LASER_R_MAX))
        return false;
    if (c->ref_ma == 0)
        return true;
    return c->ref_ma >= LASER_THRESHOLD_MIN_MA && c->ref_ma <= laser_hardware_ma(c->ohm) &&
           c->light_v >= LIGHT_MIN_V && c->light_v <= LIGHT_MAX_V && c->slope > 0 &&
           c->slope < 10 &&
           fabsf(c->ref_ma - c->threshold_ma - LASER_ABOVE_MA) < 2 * LASER_ABOVE_TOL_MA && c->ref_c > -40 && c->ref_c < LASER_TEMP_MAX_C && fabsf(c->stray_na) < STRAY_MAX_NA;
}

const char *laser_store(const laser_t *l, laser_cfg_t *c)
{
    if (l->state != LASER_ON || l->mode != LASER_MODE_SETUP || l->t < 5000)
        return "needs: laser setup MA, on for 5 s or more";
    if (!(l->n >= FIT_POINTS))
        return "no laser light yet: go higher, 1 mA at a time";
    if (!(l->threshold_ma >= LASER_THRESHOLD_MIN_MA && l->threshold_ma <= LASER_THRESHOLD_MAX_MA))
        return "laser light should start between 8 and 22 mA: don't use this laser";
    if (!(fabsf(l->set_ma - l->threshold_ma - LASER_ABOVE_MA) <= LASER_ABOVE_TOL_MA))
        return "choose a current 5 mA above laser_threshold_ma (4 to 6)";
    if (!(l->monitor_v >= LIGHT_MIN_V && l->monitor_v <= LIGHT_MAX_V))
        return "the laser's photodiode should give 0.4 to 2.4 V here: check its wiring";
    c->ref_ma = l->set_ma;
    c->ref_c = l->temp_c;
    c->threshold_ma = l->threshold_ma;
    c->light_v = l->monitor_v;
    c->slope = l->slope;
    c->stray_na = l->slow_na;
    return NULL;
}

void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open)
{
    memset(l, 0, sizeof *l);
    l->cfg = *cfg;
    l->light = l->threshold_ma = l->slope = NAN;
    l->must_see_open = must_see_open;
}

static float mode_limit(const laser_t *l, laser_mode_t mode)
{
    return mode == LASER_MODE_FOCUS  ? LASER_FOCUS_MA
           : mode == LASER_MODE_TEST ? laser_hardware_ma(l->cfg.ohm)
                                     : laser_limit_ma(&l->cfg);
}

const char *laser_start(laser_t *l, laser_mode_t mode, float ma)
{
    if (mode == LASER_MODE_NORMAL) {
        if (!(l->cfg.ref_ma > 0))
            return "no light stored yet: see laser setup";
        ma = laser_limit_ma(&l->cfg);
    } else if (mode == LASER_MODE_FOCUS) {
        ma = LASER_FOCUS_MA;
    }
    if (!(ma >= LASER_MIN_MA))
        return "current must be at least 5 mA";
    if (!(ma <= mode_limit(l, mode)))
        return "above the current limit";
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
void laser_cover_interrupt(laser_t *l) { l->cover_dropped = true; }

static void go(laser_t *l, laser_state_t s)
{
    l->state = s;
    l->t = 0;
    l->light = NAN;
    l->hold = HOLD_UNUSED;
}

static void off(laser_t *l, laser_reason_t why)
{
    l->reason = why;
    l->stops++;
    l->set_ma = 0;
    l->start_request = false;
    l->look_ms = 0; /* look at the lid at once */
    go(l, LASER_OFF);
}

static bool matches(const laser_t *l, float measured, float expected)
{
    if (l->mode == LASER_MODE_FOCUS)
        /* Resistors in the focus gauge's lead may keep the current lower. */
        return measured <= expected + MATCH_MA &&
               (expected < LASER_FOCUS_MA || measured >= FOCUS_LEAST_MA);
    return fabsf(measured - expected) <= MATCH_MA + MATCH_SHARE * expected;
}

/* ---- the lid ---- */

/* One look at the two switches, with the enable line let go. When the lid
 * opens, both must open. If only one did, the other may be stuck closed, and
 * the laser stays off until an opening shows both. */
static void look(laser_t *l, const laser_in_t *in)
{
    bool open = in->sw1_open || in->sw2_open || in->cover_mid;
    if (open && !l->opening)
        l->seen1 = l->seen2 = l->saw1 = l->saw2 = false;
    /* twice in a row, so that one odd reading proves nothing */
    l->seen1 |= in->sw1_open && l->saw1;
    l->seen2 |= in->sw2_open && l->saw2;
    l->saw1 = in->sw1_open;
    l->saw2 = in->sw2_open;
    if (open)
        l->must_see_open = !(l->seen1 && l->seen2);
    l->opening = l->lid_open = open;
}

/* ---- faults ---- */

/* Checks that hold in every state but OFF. Returns the fault, or
 * LASER_NOT_STARTED if there is none. */
static laser_reason_t common_checks(laser_t *l, const laser_in_t *in)
{
    bool real = l->mode == LASER_MODE_NORMAL || l->mode == LASER_MODE_SETUP;
    if (real && !in->detector_alive)
        return LASER_DETECTOR;
    l->warm_ms = in->temp_c < LASER_TEMP_MAX_C ? 0 : l->warm_ms + 1;
    if (l->warm_ms >= WARM_MS)
        return LASER_TOO_WARM;
    float most = l->mode == LASER_MODE_FOCUS ? LASER_FOCUS_MAX_MA
                                             : mode_limit(l, l->mode) + OVER_MA;
    /* Two readings in a row, so that one bad conversion can't trip it. */
    l->high_ms = in->current_ma <= most ? 0 : l->high_ms + 1;
    if (l->high_ms >= 2 || !(in->current_ma > -1e6f))
        return LASER_CURRENT_HIGH;
    return LASER_NOT_STARTED;
}

static bool interlock_open(laser_t *l, const laser_in_t *in)
{
    return l->cover_dropped || !in->cover_ok;
}

/* Something white in the inlet, or a part that moved, could send light out of
 * the module. Both light up the detector. */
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

/* The laser's own photodiode: too much light, or a sudden change. Warmth
 * changes the light slowly, so a jump means a fault. */
static laser_reason_t light_fault(laser_t *l)
{
    if (l->mode == LASER_MODE_FOCUS)
        return LASER_NOT_STARTED;
    if (l->mode == LASER_MODE_TEST)
        return l->monitor_v < TEST_LIGHT_V ? LASER_NOT_STARTED : LASER_REAL_LASER;
    bool normal = l->mode == LASER_MODE_NORMAL;
    bool bright = !(l->monitor_v < (normal ? BRIGHT * l->cfg.light_v : BRIGHT_V)) ||
                  (l->n >= FIT_POINTS && l->set_ma > l->threshold_ma + LASER_ABOVE_MAX_MA && !normal);
    l->bright_ms = bright ? l->bright_ms + 1 : 0;
    if (l->bright_ms >= BRIGHT_MS)
        return LASER_TOO_BRIGHT;
    /* A broken photodiode or wire reads zero. Without this check the current
     * would go up to the limit. */
    float threshold = normal ? l->cfg.threshold_ma +
                                   LASER_MA_PER_C * fmaxf(0, l->temp_c - l->cfg.ref_c)
                             : LASER_THRESHOLD_MAX_MA;
    bool dark = l->set_ma > threshold + NO_LIGHT_MA && l->t >= STEP_MS - 10 &&
                !(l->monitor_v >= NO_LIGHT_V);
    l->dark_ms = dark ? l->dark_ms + 1 : 0;
    if (l->dark_ms >= BRIGHT_MS)
        return LASER_NO_LIGHT;
    if (!normal || l->state != LASER_ON || l->t < LIGHT_START_MS) {
        l->light_slow_v = l->monitor_v;
        l->jump_ms = 0;
        return LASER_NOT_STARTED;
    }
    l->light_slow_v += (l->monitor_v - l->light_slow_v) / 10000.0f;
    bool jumped = fabsf(l->monitor_v - l->light_slow_v) > JUMP * l->light_slow_v;
    l->jump_ms = jumped ? l->jump_ms + 1 : 0;
    if (l->jump_ms >= JUMP_MS)
        return LASER_LIGHT_JUMPED;
    return l->light_slow_v < LEAST_LIGHT * l->cfg.light_v ? LASER_NO_LIGHT : LASER_NOT_STARTED;
}

static laser_reason_t running_fault(laser_t *l, const laser_in_t *in)
{
    if (interlock_open(l, in))
        return LASER_INTERLOCK;
    if (l->state < LASER_RAMP)
        return LASER_NOT_STARTED;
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
    if (in->lid_fresh)
        look(l, in);
    l->look_ms++;
    if (!l->start_request)
        return;
    l->mode = l->request_mode;
    l->target_ma = l->request_ma;
    l->start_request = false;
    l->reason = LASER_NOT_STARTED;
    l->total_ms = 0;
    l->high_ms = l->wrong_ms = l->stray_ms = l->bright_ms = l->jump_ms = l->warm_ms = 0;
    l->dark_ms = 0;
    l->n = l->sx = l->sy = l->sxx = l->sxy = 0;
    l->threshold_ma = l->slope = NAN;
    l->stray_drifted = false;
    l->set_ma = 0;
    l->stray_na = 0;
    go(l, LASER_CHECK);
}

/* First with the enable line held low, then with it let go. Every sense line
 * must read low now and high in the next state, so a broken one shows up. */
static void state_check(laser_t *l, const laser_in_t *in)
{
    if (l->t < CHECK_MS)
        return;
    if (!(in->current_ma < ZERO_MAX_MA)) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (!(in->supply_v < SUPPLY_OFF_V)) {
        off(l, LASER_SUPPLY_STUCK);
    } else if (in->cover_ok) {
        off(l, LASER_LINE_STUCK);
    } else if (l->t == CHECK_MS) {
        l->dark_na = in->detector_na;
        l->monitor_dark_v = in->monitor_v;
    } else if (l->t >= CHECK_MS + LET_GO_MS) {
        if (!in->lid_fresh) {
            off(l, LASER_LINE_STUCK);
            return;
        }
        look(l, in);
        if (l->lid_open)
            off(l, LASER_LID_OPEN);
        else if (l->must_see_open || l->lid_unsaved)
            off(l, LASER_SWITCH_STUCK);
        else if (in->cover_mid2)
            off(l, LASER_LINE_STUCK);
        else {
            l->cover_dropped = false;
            go(l, LASER_ARM);
        }
    }
}

static void state_arm(laser_t *l, const laser_in_t *in)
{
    if (l->t < SETTLE_MS)
        return;
    if (interlock_open(l, in)) {
        /* Low before the first switch: the loop is open. */
        off(l, l->cover_dropped ? LASER_INTERLOCK : in->cover_mid ? LASER_LID_OPEN : LASER_LOOP_OPEN);
    } else if (!in->cover_mid || !in->cover_mid2) {
        off(l, LASER_LINE_STUCK);
    } else if (!(in->current_ma < ZERO_MAX_MA)) {
        off(l, LASER_CURRENT_AT_ZERO);
    } else if (l->t >= ARM_MS) {
        if (!(in->supply_v > SUPPLY_ON_V && in->supply_v < SUPPLY_HIGH_V)) {
            off(l, LASER_SUPPLY_MISSING);
            return;
        }
        l->set_ma = FIRST_MA;
        go(l, LASER_RAMP);
    }
}

/* Above the threshold the light grows in a straight line with the current.
 * Fit it, and find where it would begin. */
static void fit(laser_t *l)
{
    float x = l->current_ma, y = l->monitor_v;
    if (y < FIT_FROM_V)
        return;
    l->n++;
    l->sx += x;
    l->sy += y;
    l->sxx += x * x;
    l->sxy += x * y;
    if (l->n < FIT_POINTS)
        return;
    l->slope = (l->n * l->sxy - l->sx * l->sy) / (l->n * l->sxx - l->sx * l->sx);
    l->threshold_ma = (l->sx - l->sy / l->slope) / l->n;
}

static void state_ramp(laser_t *l, const laser_in_t *in)
{
    if (l->t < STEP_MS)
        return;
    if (!matches(l, in->current_ma, l->set_ma)) {
        off(l, LASER_CURRENT_WRONG);
        return;
    }
    fit(l);
    bool normal = l->mode == LASER_MODE_NORMAL;
    if (normal)
        l->target_ma = laser_limit_at_ma(&l->cfg, l->temp_c);
    float want = l->cfg.light_v;
    float step = l->monitor_v < FIT_FROM_V ? STEP_MA : STEP_MA / 2;
    bool bright = normal && l->monitor_v >= want;
    if (bright || l->set_ma >= l->target_ma) {
        if (normal && l->monitor_v < LEAST_LIGHT * want) {
            off(l, LASER_NO_LIGHT);
        } else if (normal && (l->n >= FIT_POINTS || bright) &&
                   !(l->slope > SLOPE_LOW * l->cfg.slope && l->slope < SLOPE_HIGH * l->cfg.slope)) {
            off(l, LASER_LIGHT_WRONG);
        } else {
            l->wrong_ms = 0;
            if (bright)
                l->set_ma -= step / 2;
            go(l, LASER_ON);
        }
        return;
    }
    l->set_ma = fminf(l->target_ma, l->set_ma + step);
    l->t = 0;
}

/* Move the current slowly so that the light stays at its stored value. */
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
    if (l->jump_ms)
        return;
    const float step = HOLD_RATE / 1000.0f;
    float error = 1.0f - l->light, limit = laser_limit_at_ma(c, l->temp_c);
    float set = l->set_ma + fmaxf(-step, fminf(step, HOLD_GAIN / 1000.0f * error));
    l->hold = fabsf(error) < HOLD_NEAR    ? HOLD_STEADY
              : error > 0 && set >= limit ? HOLD_AT_LIMIT
                                          : HOLD_ADJUSTING;
    l->set_ma = fmaxf(LASER_MIN_MA, fminf(limit, set));
}

static void state_on(laser_t *l, const laser_in_t *in)
{
    l->wrong_ms = matches(l, in->current_ma, l->set_ma) ? 0 : l->wrong_ms + 1;
    if (l->wrong_ms >= WRONG_MS) {
        off(l, LASER_CURRENT_WRONG);
    } else if (l->mode == LASER_MODE_NORMAL) {
        hold_light(l);
    } else if (l->start_request) {
        l->start_request = false;
        l->target_ma = l->request_ma;
        l->set_ma = fminf(l->set_ma, l->target_ma);
        go(l, LASER_RAMP);
    }
}

void laser_tick(laser_t *l, const laser_in_t *in, laser_out_t *out)
{
    l->current_ma = in->current_ma;
    l->temp_c = in->temp_c;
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
        laser_reason_t fault = common_checks(l, in);
        if (fault == LASER_NOT_STARTED && l->state >= LASER_RAMP)
            fault = running_fault(l, in);
        if (fault != LASER_NOT_STARTED)
            off(l, fault);
    }

    switch (l->state) {
    case LASER_OFF: state_off(l, in); break;
    case LASER_CHECK: state_check(l, in); break;
    case LASER_ARM: state_arm(l, in); break;
    case LASER_RAMP: state_ramp(l, in); break;
    case LASER_ON: state_on(l, in); break;
    }

    /* While off or checking, let the line go now and then to see the lid. */
    uint32_t go_ms = l->state == LASER_OFF                              ? l->look_ms % LOOK_EVERY_MS
                     : l->state == LASER_CHECK && l->t >= CHECK_MS ? l->t - CHECK_MS
                                                                       : LET_GO_MS;
    out->line = l->state >= LASER_ARM ? LINE_HIGH : go_ms < LET_GO_MS ? LINE_LET_GO : LINE_LOW;
    out->want_lid = go_ms == LET_GO_MS - 1;
    out->set_connected = l->state >= LASER_RAMP && l->set_ma > 0;
    out->set_v = l->set_ma / ma_per_v(l->cfg.ohm);
}
