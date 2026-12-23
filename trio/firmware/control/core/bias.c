#include "bias.h"
#include <math.h>

/* U60 with R1104 to R1108: more HV_SET volts give fewer volts. */
#define TOP_V 184.2f
#define V_PER_SET 25.79f
#define RATE 60.0f                /* V/s */
#define NEAR_V 3.0f

float bias_volts(float at_25, float per_c, float temp_c)
{
    if (isnan(temp_c))
        temp_c = 25;
    temp_c = fmaxf(-20, fminf(65, temp_c));
    return fmaxf(BIAS_MIN_V, fminf(BIAS_MAX_V, at_25 + per_c * (temp_c - 25)));
}

void bias_start(bias_t *b)
{
    if (b->state != BIAS_OFF)
        return;
    *b = (bias_t){.state = BIAS_SETTLE, .volts = BIAS_MIN_V};
}

void bias_stop(bias_t *b)
{
    b->state = BIAS_OFF;
    b->volts = BIAS_MIN_V;
    b->t = b->good_s = b->wrong_s = 0;
}

void bias_tick(bias_t *b, float volts, float measured, float dt, bias_out_t *out)
{
    b->measured = measured;
    b->t += dt;
    switch (b->state) {
    case BIAS_OFF:
        break;
    case BIAS_SETTLE: /* HV_SET must be at its lowest voltage before HV_EN rises */
        if (b->t >= 0.3f) {
            b->state = BIAS_ON;
            b->t = 0;
        }
        break;
    case BIAS_ON:
        b->volts += fmaxf(-RATE * dt, fminf(RATE * dt, volts - b->volts));
        /* Rising takes 0.4 s. Falling is slow, because little current flows,
         * so only too much counts as wrong at once, and any error after 5 s. */
        bool off = !(fabsf(measured - b->volts) < 2 * NEAR_V);
        b->wrong_s = off && b->t > 1 ? b->wrong_s + dt : 0;
        b->good_s = b->volts == volts && fabsf(measured - volts) < NEAR_V ? b->good_s + dt : 0;
        if (measured > BIAS_MAX_V + 6 || b->wrong_s >= 5) {
            bias_stop(b);
            b->fault = true;
        }
        break;
    }
    out->enable = b->state == BIAS_ON;
    out->set_v = fmaxf(0, fminf(3.3f, (TOP_V - b->volts) / V_PER_SET));
}

bool bias_steady(const bias_t *b) { return b->state == BIAS_ON && b->good_s >= 1; }
