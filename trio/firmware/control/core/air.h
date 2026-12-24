/* Air through Trio: the pump holds the air speed at the lasers.
 *
 * The pressure from before the nozzle to the chamber gives the speed. A second
 * sensor measures the air that leaves the instrument. The clean air goes round
 * in a loop, so this equals the air that was sampled.
 */
#ifndef TRIO_AIR_H
#define TRIO_AIR_H
#include <stdbool.h>
#include <stdint.h>

/* Honeywell HSCMRRN100MD2A3: +-100 mbar, I2C address 0x28 */
#define NOZZLE_ADDR 0x28
/* b: 4 bytes. False if the sensor reports a fault or has nothing new. */
bool nozzle_parse(const uint8_t b[4], float *pa, float *temp_c);

/* kg/m3, moist air */
float air_density(float pa, float temp_c, float humidity);
/* factor: real speed / speed without losses */
float nozzle_speed(float drop_pa, float density, float factor);

#define PUMP_MIN_V 3.1f           /* PUMP_SET 3.3 V */
#define PUMP_MAX_V 10.9f          /* PUMP_SET 0 V */
#define PUMP_SPARE_V 0.5f         /* the supply needs this much more than it gives */
#define PUMP_START_V 4.0f         /* default for start_v */
#define PUMP_STALL_V 6.0f         /* it must move air at this voltage */
#define PUMP_HIGH_V 9.0f          /* normal is 6 V: the filters are full */
#define PUMP_HOTTEST_C 50.0f      /* of the air around it. control.c watches this */

typedef enum { PUMP_OFF, PUMP_SETTLE, PUMP_STARTING, PUMP_RUNNING } pump_state_t;
typedef enum {
    PUMP_OK,
    PUMP_NO_AIR,                  /* almost no pressure at the nozzle at PUMP_STALL_V */
    PUMP_NO_SENSOR,
    PUMP_TOO_WEAK,                /* full voltage does not reach the speed */
    PUMP_SUPPLY,                  /* its voltage isn't what was asked for */
    PUMP_LOW_INPUT,
} pump_fault_t;

typedef struct {
    pump_state_t state;
    pump_fault_t fault;
    float target;                 /* m/s */
    float start_v, volts, top_v;
    float t, no_air_s, no_sensor_s, good_s, weak_s, high_s, wrong_s, low_s;
    float turned_v;               /* when air first moved, NAN if not yet */
} pump_t;

typedef struct { bool enable; float set_v; } pump_out_t;

void pump_init(pump_t *p);
void pump_start(pump_t *p, float target_m_s, float start_v);
void pump_stop(pump_t *p);
/* Every 0.1 s. speed: m/s, NAN if the sensor did not answer. input_v: from the
 * plug. measured_v: at the pump. */
void pump_tick(pump_t *p, float speed, float input_v, float measured_v, float dt, pump_out_t *out);
bool pump_steady(const pump_t *p);   /* within 2% for 3 s */
bool pump_high(const pump_t *p);
const char *pump_fault_text(pump_fault_t f);
#endif
