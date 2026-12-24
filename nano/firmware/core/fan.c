#include "fan.h"
#include <math.h>

#define ENOUGH 100u               /* scatter signals for one answer, good to about 2% */
#define LEAST_S 2.0f              /* the fan needs about 1 s to follow */
#define GAIN 0.8f                 /* V per m/s. The fan gives about 0.7 m/s per V */
#define STEP_V 0.2f
/* A scatter signal of standard deviation s has area / height = 2.507 s, and is 4 s long
 * between the points at 1/e2 of its height. The amplifier and the short
 * averaging add this much to s squared, in us squared. */
#define SPREAD 3.8f

void fan_init(fan_t *f, float sheet_um, float target, float volts)
{
    *f = (fan_t){.sheet_um = sheet_um, .target = target, .volts = volts, .speed = NAN};
}

float fan_speed(float sheet_um, float width_us)
{
    float s = width_us / 2.5066f, s2 = s * s - SPREAD;
    return s2 > 0.5f ? sheet_um / (4 * sqrtf(s2)) : NAN;
}

void scatter_add(scatter_t *f, float width_us)
{
    int k = width_us > LONG_US;
    f->sum[k] += width_us;
    f->n[k]++;
}

uint32_t scatter_count(const scatter_t *f) { return f->n[f->n[1] > f->n[0]]; }

float scatter_width(const scatter_t *f)
{
    int k = f->n[1] > f->n[0];
    return f->n[k] ? f->sum[k] / (float)f->n[k] : NAN;
}

void fan_tick(fan_t *f, float dt)
{
    f->age_s += dt;
    f->time_s += dt;
    if (scatter_count(&f->scatter) < ENOUGH || f->time_s < LEAST_S)
        return;
    float v = fan_speed(f->sheet_um, scatter_width(&f->scatter));
    f->scatter = (scatter_t){0};
    f->time_s = 0;
    if (isnan(v))
        return;
    f->speed = v;
    f->age_s = 0;
    float step = GAIN * (f->target - v);
    f->volts += fmaxf(-STEP_V, fminf(STEP_V, step));
    f->volts = fmaxf(FAN_MIN_V, fminf(FAN_MAX_V, f->volts));
}

bool fan_weak(const fan_t *f)
{
    return f->volts >= FAN_MAX_V && f->speed < 0.9f * f->target;
}

bool fan_unsure(const fan_t *f) { return isnan(f->speed) || f->age_s > FAN_OLD_S; }
