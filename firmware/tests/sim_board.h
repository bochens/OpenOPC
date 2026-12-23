/* A simulated main board r4, laser, pump and air path. It implements
 * board_api.h, so the real instrument code runs on it unchanged. */
#ifndef SIM_BOARD_H
#define SIM_BOARD_H
#include "signal.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    /* the world: change these at any time */
    bool trap, sw1, sw2;         /* switches closed */
    bool jp1;
    bool diode;                  /* false: nothing plugged in */
    bool temp_sensor;            /* false: open */
    float laser_c;
    float current_error;         /* driver gives this times the setting */
    float imon_error;            /* and the monitor reads this times it */
    float trap_reflection;       /* 1 = normal, 0 = glass gone */
    float pump_gain;             /* cm3/s per volt above 0.6 V */
    bool flow_sensor;
    bool samples_stop;
    bool quiet_signal;           /* constant detector level: runs faster */
    bool usb;                    /* somebody is listening */
    signal_t signal;
    /* what the board does */
    bool enable, set_connected;
    float set_v, c29_v, current_ma;
    bool arm;                    /* LASER_ARM: enable and all switches */
    bool pump_on;
    float pump_v, flow;
    int leds;
    uint32_t ms;
    uint8_t flash[512];
    int stores;
    int light_ms;                /* time with more than 5 mA */
} sim_t;
extern sim_t sim;

void sim_reset(uint64_t seed);   /* power up with everything in order */
void sim_run(int ms);
void sim_lift_cover(void);        /* open and close it, as is needed after power-up */
void sim_command(const char *text);
/* All text received since the last sim_clear. */
extern char sim_log[1 << 20];
void sim_clear(void);
bool sim_saw(const char *text);
/* Last value of a number in the last line that has it, else NAN */
double sim_value(const char *name);
/* Called every simulated ms after the firmware ran */
extern void (*sim_hook)(void);
#endif
