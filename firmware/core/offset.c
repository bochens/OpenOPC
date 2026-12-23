#include "offset.h"
#include <math.h>

/* hi = 16 lo - 15 base, all in converter counts */
#define SETTLE_S 0.3f

void offset_init(offset_t *o) { o->ready = false; o->wait_s = SETTLE_S; o->trim = 0; }

static uint16_t clamp(float c) { return (uint16_t)(c < 0 ? 0 : c > 4095 ? 4095 : lroundf(c)); }

bool offset_tick(offset_t *o, float hi, float lo, float dt)
{
    o->wait_s -= dt;
    if (o->wait_s > 0)
        return false;
    float error = hi - OFFSET_REST;
    bool clipped = hi < 40 || hi > 3800;
    if (!clipped && fabsf(error) < (o->ready ? 45.0f : 15.0f)) {
        o->ready = true;
        return false;
    }
    if (o->ready && !clipped && fabsf(error) < 300) {
        /* slow drift: one step moves the level by 15 counts, slowly enough
         * for the running median to follow */
        o->code = clamp(o->code + (error > 0 ? 1.0f : -1.0f));
        return false;
    }
    o->ready = false;
    o->wait_s = SETTLE_S;
    /* A full channel says nothing about how far off it is: use the other. */
    if (!clipped) {
        o->code = clamp(o->code + error / 15.0f);
        return true;
    }
    uint16_t code = clamp((16.0f * lo - OFFSET_REST) / 15.0f + (float)o->trim);
    if (code == o->code) { /* tried already, and still full */
        o->trim += hi < 40 ? -20 : 100;
        code = clamp((float)code + (hi < 40 ? -20.0f : 100.0f));
    }
    o->code = code;
    return true;
}
