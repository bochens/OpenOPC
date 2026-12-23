/* Pump control: starts slowly, then holds the measured flow. Call every 0.1 s.
 *
 * The two pumps share one voltage and one flow sensor, so this treats them as one.
 * If one of them fails, the other can still move air, and then only the voltage
 * shows it: it rises until the flow is right again.
 *
 * A vane pump rubs, so it needs more voltage to start turning than to keep
 * turning. The voltage rises to start_v within a second, and then further until
 * air flows. */
#ifndef OPC_PUMP_H
#define OPC_PUMP_H
#include <stdbool.h>

#define PUMP_MIN_V 1.2f      /* PUMP_SET can't go above about 3.1 V */
#define PUMP_MAX_V 4.7f
#define PUMP_START_V 2.0f    /* default for start_v */
#define PUMP_LEAST_SUPPLY_V 4.3f
#define PUMP_HIGH_V 4.2f     /* little left to hold the flow with */
#define PUMP_RISE_V 0.8f     /* above normal_v by more than this: one pump does the work of two */

typedef enum { PUMP_OFF, PUMP_SETTLE, PUMP_STARTING, PUMP_RUNNING } pump_state_t;
typedef enum {
    PUMP_OK,
    PUMP_NO_FLOW,       /* nothing moved within 2 s of reaching start_v, or flow vanished */
    PUMP_NO_SENSOR,     /* flow sensor stopped answering */
    PUMP_WEAK_SUPPLY,   /* 5 V supply sagged while the pump started */
    PUMP_OVERLOAD,      /* full speed was not enough for 5 s */
    PUMP_ROSE,          /* PUMP_RISE_V above normal_v for 5 s */
} pump_fault_t;

typedef struct {
    pump_state_t state;
    pump_fault_t fault;
    float target;       /* cm3/s */
    float volts, start_v;
    float normal_v;     /* voltage that held this flow when all was well, 0 = not stored */
    float t, no_flow_s, no_sensor_s, good_s, weak_s, high_s, rose_s;
    int low_supply;
    float turned_v;     /* pump voltage when air first flowed, NAN if not yet. A
                           little high, because the flow reading comes late */
} pump_t;

typedef struct { bool enable; float set_v; } pump_out_t;

void pump_init(pump_t *p);
void pump_start(pump_t *p, float target_cm3_s, float start_v, float normal_v);
void pump_stop(pump_t *p);
/* Tell it the 5 V supply while it starts, every 0.1 s before pump_tick. */
void pump_supply(pump_t *p, float volts);
/* flow is NAN when the sensor did not answer */
void pump_tick(pump_t *p, float flow, float dt, pump_out_t *out);
bool pump_steady(const pump_t *p);  /* within 5% for 3 s */
bool pump_high(const pump_t *p);    /* close to full speed: filters are filling up */
const char *pump_fault_text(pump_fault_t f);
#endif
