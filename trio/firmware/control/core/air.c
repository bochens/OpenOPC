#include "air.h"
#include <math.h>
#include <string.h>

/* U3 with R30 to R33: more PUMP_SET volts give fewer pump volts. */
#define TOP_V 10.99f
#define V_PER_SET 2.404f
#define CLIMB_RATE 1.0f           /* V/s above start_v, while nothing moves */
#define GAIN 0.06f                /* V/s per m/s of error */
#define MAX_RATE 1.0f             /* V/s */
#define FIRST_AIR 4.0f            /* m/s. The pump turns */
#define LEAST_AIR 22.0f           /* 0.3 kPa. Less means that it is stalled */
#define LEAST_INPUT_V 10.5f       /* as for the lasers */
#define WRONG_V 1.0f

bool nozzle_parse(const uint8_t b[4], float *pa, float *temp_c)
{
    if (b[0] >> 6)
        return false;
    int p = (b[0] & 63) << 8 | b[1], t = b[2] << 3 | b[3] >> 5;
    if (p == 0 || p == 0x3FFF)
        return false; /* a line that is stuck */
    *pa = ((float)p - 1638.4f) * 20000.0f / 13107.2f - 10000.0f; /* 10% to 90% of 2^14 */
    *temp_c = (float)t * 200.0f / 2047.0f - 50.0f;
    return true;
}

float air_density(float pa, float temp_c, float humidity)
{
    float t = temp_c + 273.15f;
    float vapour = humidity / 100 * 611.2f * expf(17.62f * temp_c / (243.12f + temp_c));
    return (pa - 0.378f * vapour) / (287.05f * t);
}

float nozzle_speed(float drop_pa, float density, float factor)
{
    return drop_pa > 0 ? factor * sqrtf(2 * drop_pa / density) : 0;
}

void pump_init(pump_t *p)
{
    memset(p, 0, sizeof *p);
    p->volts = PUMP_MIN_V;
    p->turned_v = NAN;
}

void pump_start(pump_t *p, float target, float start_v)
{
    p->target = target;
    if (p->state != PUMP_OFF)
        return;
    pump_init(p);
    p->target = target;
    p->start_v = start_v;
    p->state = PUMP_SETTLE;
}

void pump_stop(pump_t *p) { p->state = PUMP_OFF; p->volts = PUMP_MIN_V; }

static void fail(pump_t *p, pump_fault_t f) { pump_stop(p); p->fault = f; }

/* How long something has been true */
static float lasting(float s, bool yes, float dt) { return yes ? s + dt : 0; }

static void running(pump_t *p, float speed, float dt)
{
    p->no_air_s = lasting(p->no_air_s, speed < LEAST_AIR, dt);
    float rate = fmaxf(-MAX_RATE, fminf(MAX_RATE, GAIN * (p->target - speed)));
    p->volts = fmaxf(PUMP_MIN_V, fminf(p->top_v, p->volts + rate * dt));
    p->good_s = lasting(p->good_s, fabsf(speed - p->target) < 0.02f * p->target, dt);
    p->weak_s = lasting(p->weak_s, p->volts >= p->top_v && speed < 0.95f * p->target, dt);
    p->high_s = lasting(p->high_s, p->volts >= PUMP_HIGH_V, dt);
    if (p->no_air_s >= 2)
        fail(p, PUMP_NO_AIR);
    else if (p->weak_s >= 5) /* against a blocked nozzle it would only get hot */
        fail(p, PUMP_TOO_WEAK);
}

void pump_tick(pump_t *p, float speed, float input_v, float measured_v, float dt, pump_out_t *out)
{
    bool bad = isnan(speed), settling = p->state == PUMP_SETTLE;
    p->top_v = fmaxf(PUMP_MIN_V, fminf(PUMP_MAX_V, input_v - PUMP_SPARE_V));
    if (p->state >= PUMP_STARTING) {
        p->no_sensor_s = lasting(p->no_sensor_s, bad, dt);
        p->low_s = lasting(p->low_s, !(input_v >= LEAST_INPUT_V), dt);
        p->wrong_s = lasting(p->wrong_s, !(fabsf(measured_v - p->volts) < WRONG_V), dt);
        if (p->low_s > 0.15f) /* first: then the others are no fault of the board */
            fail(p, PUMP_LOW_INPUT);
        else if (p->no_sensor_s >= 1)
            fail(p, PUMP_NO_SENSOR);
        else if (p->wrong_s >= 1)
            fail(p, PUMP_SUPPLY);
    }
    switch (p->state) {
    case PUMP_OFF:
        break;
    case PUMP_SETTLE: /* PUMP_SET is at its slowest before PUMP_EN rises */
        p->t += dt;
        if (p->t >= 0.2f) {
            p->state = PUMP_STARTING;
            p->t = 0;
        }
        break;
    case PUMP_STARTING:
        p->t += dt;
        if (isnan(p->turned_v) && speed >= FIRST_AIR)
            p->turned_v = p->volts;
        if (p->t < 1)
            p->volts = fminf(p->top_v, PUMP_MIN_V + (p->start_v - PUMP_MIN_V) * p->t);
        else if (speed >= LEAST_AIR)
            p->state = PUMP_RUNNING;
        else if (!bad) {
            float top = fminf(p->top_v, fmaxf(PUMP_STALL_V, p->start_v));
            p->no_air_s = lasting(p->no_air_s, p->volts >= top, dt);
            p->volts = fminf(top, p->volts + CLIMB_RATE * dt);
            if (p->no_air_s >= 2)
                fail(p, PUMP_NO_AIR);
        }
        break;
    case PUMP_RUNNING:
        if (!bad)
            running(p, speed, dt);
        break;
    }
    out->enable = !settling && p->state >= PUMP_STARTING;
    out->set_v = fmaxf(0, fminf(3.3f, (TOP_V - p->volts) / V_PER_SET));
}

bool pump_steady(const pump_t *p) { return p->state == PUMP_RUNNING && p->good_s >= 3; }
bool pump_high(const pump_t *p) { return p->state == PUMP_RUNNING && p->high_s >= 5; }

const char *pump_fault_text(pump_fault_t f)
{
    static const char *const t[] = {"none", "the pump moves almost no air: stalled, or a hose is off or blocked", "the nozzle's pressure sensor doesn't answer",
                                    "full pump voltage doesn't reach the air speed: blocked, leaking or full filters",
                                    "the pump's voltage isn't what was asked for", "the supply is below 10.5 V"};
    return t[f];
}
