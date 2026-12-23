#include "pump.h"
#include <math.h>
#include <string.h>

/* U9 with R35 to R38 on main board r8: more PUMP_SET volts give fewer pump volts.
 * Boards r6 and r7 come out within 0.01 V of this. */
#define FB_V 0.6f
#define R35 56.0f
#define R36 9.76f
#define R37_38 49.2f
#define CLIMB_RATE 1.5f      /* V/s above start_v, while nothing moves */
#define GAIN 0.7f            /* V/s per cm3/s of error */
#define MAX_RATE 1.0f        /* V/s */
#define FIRST_FLOW 0.1f      /* cm3/s. Air moves, so the pump turns */
#define MIN_FLOW 0.2f        /* cm3/s. Below this the pump counts as stuck */
#define TOO_HARD_S 5.0f

void pump_init(pump_t *p) { memset(p, 0, sizeof *p); p->volts = PUMP_MIN_V; p->turned_v = NAN; }

void pump_start(pump_t *p, float target, float start_v, float normal_v)
{
    p->target = target;
    if (p->state != PUMP_OFF)
        return;
    pump_init(p);
    p->target = target;
    p->start_v = start_v;
    p->normal_v = normal_v;
    p->state = PUMP_SETTLE;
}

void pump_stop(pump_t *p) { p->state = PUMP_OFF; p->volts = PUMP_MIN_V; }

static void fail(pump_t *p, pump_fault_t f) { pump_stop(p); p->fault = f; }

void pump_supply(pump_t *p, float volts)
{
    if (p->state != PUMP_STARTING)
        return;
    /* twice in a row, so that one bad reading can't stop it */
    p->low_supply = volts < PUMP_LEAST_SUPPLY_V ? p->low_supply + 1 : 0;
    if (p->low_supply >= 2)
        fail(p, PUMP_WEAK_SUPPLY);
}

void pump_tick(pump_t *p, float flow, float dt, pump_out_t *out)
{
    bool bad = isnan(flow);
    bool settling = p->state == PUMP_SETTLE;
    p->no_sensor_s = bad ? p->no_sensor_s + dt : 0;

    switch (p->state) {
    case PUMP_OFF:
        break;
    case PUMP_SETTLE: /* PUMP_SET is at its slowest before PUMP_EN rises */
        p->state = PUMP_STARTING;
        p->t = 0;
        break;
    case PUMP_STARTING:
        p->t += dt;
        if (isnan(p->turned_v) && flow >= FIRST_FLOW)
            p->turned_v = p->volts;
        if (p->no_sensor_s >= 2.0f)
            fail(p, PUMP_NO_SENSOR);
        else if (flow >= 0.8f * p->target || (p->t >= 1.0f && flow >= MIN_FLOW))
            p->state = PUMP_RUNNING; /* at once, so that a strong pump doesn't overshoot */
        else if (p->t >= 3.0f)
            fail(p, bad ? PUMP_NO_SENSOR : PUMP_NO_FLOW);
        else if (p->t < 1.0f)
            p->volts = PUMP_MIN_V + (p->start_v - PUMP_MIN_V) * p->t;
        else if (!bad) /* it does not turn yet */
            p->volts = fminf(PUMP_MAX_V, p->start_v + CLIMB_RATE * (p->t - 1.0f));
        break;
    case PUMP_RUNNING:
        p->no_flow_s = !bad && flow < MIN_FLOW ? p->no_flow_s + dt : 0;
        if (p->no_flow_s >= 2.0f || p->no_sensor_s >= 1.0f) {
            fail(p, p->no_sensor_s >= 1.0f ? PUMP_NO_SENSOR : PUMP_NO_FLOW);
            break;
        }
        if (bad)
            break;
        {
            float rate = GAIN * (p->target - flow);
            rate = fmaxf(-MAX_RATE, fminf(MAX_RATE, rate));
            p->volts = fmaxf(PUMP_MIN_V, fminf(PUMP_MAX_V, p->volts + rate * dt));
        }
        p->good_s = fabsf(flow - p->target) < 0.05f * p->target ? p->good_s + dt : 0;
        p->weak_s = p->volts >= PUMP_MAX_V && flow < 0.95f * p->target ? p->weak_s + dt : 0;
        p->high_s = p->volts >= PUMP_HIGH_V ? p->high_s + dt : 0;
        p->rose_s = p->normal_v > 0 && p->volts > p->normal_v + PUMP_RISE_V ? p->rose_s + dt : 0;
        /* The other pump may have failed, or its fuse has opened. */
        if (p->weak_s >= TOO_HARD_S)
            fail(p, PUMP_OVERLOAD);
        else if (p->rose_s >= TOO_HARD_S)
            fail(p, PUMP_ROSE);
        break;
    }
    out->enable = !settling && (p->state == PUMP_STARTING || p->state == PUMP_RUNNING);
    float v = FB_V + R37_38 * (FB_V / R36 - (p->volts - FB_V) / R35);
    out->set_v = fmaxf(0, fminf(3.3f, v));
}

bool pump_steady(const pump_t *p) { return p->state == PUMP_RUNNING && p->good_s >= 3.0f; }
bool pump_high(const pump_t *p) { return p->state == PUMP_RUNNING && p->high_s >= TOO_HARD_S; }

const char *pump_fault_text(pump_fault_t f)
{
    static const char *const t[] = {"none", "no flow", "flow sensor not answering",
                                    "5 V supply too weak to start the pump",
                                    "full speed is not enough: check filters, hoses and both pumps' wires",
                                    "needs far more voltage than stored: check both pumps' wires, "
                                    "filters and hoses"};
    return t[f];
}
