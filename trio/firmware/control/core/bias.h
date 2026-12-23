/* The 99 to 184 V supply of the violet sensor. Its gain depends on this
 * voltage and on the temperature, so the voltage follows the temperature. */
#ifndef TRIO_BIAS_H
#define TRIO_BIAS_H
#include <stdbool.h>

#define BIAS_MIN_V 99.5f
#define BIAS_MAX_V 183.0f

typedef enum { BIAS_OFF, BIAS_SETTLE, BIAS_ON } bias_state_t;

typedef struct {
    bias_state_t state;
    bool fault;                   /* its voltage wasn't what was asked for */
    float volts, measured, t, wrong_s, good_s;
} bias_t;

typedef struct { bool enable; float set_v; } bias_out_t;

/* at_25: the voltage from the sensor's calibration at 25 C. per_c: how much
 * more it needs for each degree above. */
float bias_volts(float at_25, float per_c, float temp_c);
void bias_start(bias_t *b);
void bias_stop(bias_t *b);
/* Every 0.1 s. volts: what is wanted now. measured: from HV_MON */
void bias_tick(bias_t *b, float volts, float measured, float dt, bias_out_t *out);
bool bias_steady(const bias_t *b);
#endif
