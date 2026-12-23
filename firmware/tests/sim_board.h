/* A simulated main board r4, laser, pump and air path. It implements
 * board_api.h, so the real instrument code runs on it unchanged. */
#ifndef SIM_BOARD_H
#define SIM_BOARD_H
#include "cover_log.h"
#include "signal.h"
#include "sim_card.h"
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
    float efficiency;            /* light at a given current, 1 = as designed */
    float trap_reflection;       /* 1 = normal, 0 = glass gone */
    float pump_gain;             /* cm3/s per volt above 0.6 V */
    bool flow_sensor;
    float supply_v;              /* the 5 V supply, less 1 ohm x pump current */
    float pump_ma;               /* current the running pump draws */
    bool samples_stop;
    bool quiet_signal;           /* constant detector level: runs faster */
    bool usb;                    /* somebody is listening */
    int usb_rate;                /* bytes per ms through an 8 KB queue, 0 = no limit */
    bool power_up;               /* how the last start came about */
    bool crystal;                /* of the battery-backed clock */
    int flash_trouble;           /* 1: writes fail. 2: power fails during the write */
    signal_t signal;
    /* what the board does */
    bool enable, set_connected;
    float set_v, c29_v, current_ma;
    bool arm;                    /* LASER_ARM: enable and all switches */
    bool pump_on;
    float pump_v, flow;
    int leds;                    /* lit in the last second: 1 = blue, 2 = yellow */
    uint32_t lit_ms[2];
    int blinks[2];               /* so far: blue, yellow */
    uint32_t ms;
    uint8_t flash[512];
    int stores;
    uint32_t cover_log[COVER_RECORDS][2];
    int cover_stores;
    bool lit_store;              /* flash was written with the laser on */
    int usb_queue;
    int light_ms;                /* time with more than 5 mA */
} sim_t;
extern sim_t sim;
/* The battery-backed clock, in seconds since 1970, 0: not set. It goes on
 * through sim_reset; the time without power is up to the test. */
extern uint32_t sim_clock;

void sim_reset(uint64_t seed);   /* power up with everything in order, flash as it was */
void sim_run(int ms);
void sim_lift_cover(void);        /* open and close it, as is needed with empty flash */
void sim_command(const char *text);
/* All text received since the last sim_clear. */
extern char sim_log[1 << 20];
void sim_clear(void);
bool sim_saw(const char *text);
/* Last value of a number in the last line that has it, else NAN */
double sim_value(const char *name);
/* Called every simulated ms after the firmware ran */
extern void (*sim_hook)(void);
extern bool sim_in_card_wait; /* the hook was called while the card was busy */
#endif
