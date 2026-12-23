/* Pump control: starts slowly, then holds the measured flow. Call every 0.1 s. */
#ifndef OPC_PUMP_H
#define OPC_PUMP_H
#include <stdbool.h>

typedef enum { PUMP_OFF, PUMP_SETTLE, PUMP_STARTING, PUMP_RUNNING } pump_state_t;
typedef enum {
    PUMP_OK,
    PUMP_NO_FLOW,       /* nothing moved within 2 s, or flow vanished */
    PUMP_NO_SENSOR,     /* flow sensor stopped answering */
} pump_fault_t;

typedef struct {
    pump_state_t state;
    pump_fault_t fault;
    float target;       /* cm3/s */
    float volts;
    float t, no_flow_s, no_sensor_s, good_s, weak_s;
} pump_t;

typedef struct { bool enable; float set_v; } pump_out_t;

void pump_init(pump_t *p);
void pump_start(pump_t *p, float target_cm3_s);
void pump_stop(pump_t *p);
/* flow is NAN when the sensor did not answer */
void pump_tick(pump_t *p, float flow, float dt, pump_out_t *out);
bool pump_steady(const pump_t *p);  /* within 5% for 3 s */
bool pump_weak(const pump_t *p);    /* full speed is not enough: blocked? */
const char *pump_fault_text(pump_fault_t f);
#endif
