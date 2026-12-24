#include "cooling.h"
#include <math.h>
#include <string.h>

void fan_init(fan_t *f) { memset(f, 0, sizeof *f); }
void fan_forgive(fan_t *f) { f->blocked = false; f->slow_s = 0; }

static float wanted(float c)
{
    if (!(c < FAN_HOT_C))
        return 1;
    float up = fmaxf(0, (c - FAN_COOL_C) / (FAN_HOT_C - FAN_COOL_C));
    return FAN_LEAST + (1 - FAN_LEAST) * up;
}

void fan_tick(fan_t *f, bool needed, float hottest_c, int pulses, float dt)
{
    /* averaged over about half a second, because few pulses come in 0.1 s */
    f->rpm += ((float)pulses * 30 / dt - f->rpm) * fminf(1, dt / 0.5f);
    f->share = needed || hottest_c > FAN_COOL_C ? wanted(hottest_c) : 0;
    bool turns = f->rpm >= FAN_STUCK_RPM;
    f->slow_s = f->share > 0 && !turns ? f->slow_s + dt : 0;
    f->good_s = f->share > 0 && turns ? f->good_s + dt : 0;
    if (f->slow_s >= FAN_START_S)
        f->blocked = true;
}

bool fan_turns(const fan_t *f) { return !f->blocked && f->good_s >= 1; }
