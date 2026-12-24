/* A simulated OpenOPC Nano: board, laser, lid, host loop, fan and air. It
 * implements board_api.h, so the real instrument code runs on it unchanged. */
#ifndef SIM_BOARD_H
#define SIM_BOARD_H
#include "board_api.h"
#include "cover_log.h"
#include "signal.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum { LOAD_LASER, LOAD_NOTHING, LOAD_RESISTOR, LOAD_LASER_IN_GAUGE } load_t;

typedef struct {
    /* the world: change these at any time */
    bool sw1, sw2, loop;         /* closed */
    load_t load;
    float ohm;                   /* R35 with R36, as really fitted */
    float laser_c;               /* warmth of the laser and the processor */
    float threshold_25;          /* laser threshold at 25 C, mA */
    float mw_per_ma;
    float monitor_v_per_mw;      /* 0: its wire is broken */
    float current_error;         /* driver gives this times the setting */
    float imon_error;            /* and the reading is this times the current */
    bool u8_stuck;               /* the laser's 5 V can't be switched off */
    bool no_supply;              /* it can't be switched on */
    int ok_line, mid_line, mid2_line; /* -1 works, 0 or 1 stuck there */
    float stray_na;              /* at 5 mW */
    float supply_v;
    bool fan_turns;              /* false: stuck */
    float fan_start_v;           /* a standing fan needs this much */
    float fan_gain;              /* m/s per V above 1 V */
    float sheet_um;              /* real thickness of the light, 1/e2 */
    bool samples_stop;
    bool quiet_signal;           /* constant detector level: runs faster */
    int listening;               /* ports that somebody reads */
    int rate[2];                 /* bytes per ms from its 2 KB queue: serial, USB. 0 = no limit */
    int flash_trouble;           /* 1: writes fail. 2: power fails during the write */
    signal_t signal;
    /* what the board does */
    int line;                    /* laser_line_t */
    bool set_connected, want_lid;
    float set_v, c37_v, las_v, current_ma, mw;
    bool arm;                    /* LASER_ARM: enable, loop and both switches */
    bool floating;               /* last level between the switches */
    bool fan_on;
    float fan_v, speed;
    bool fan_moving;
    bool lamp;
    uint32_t ms;
    uint8_t flash[512];
    int stores;
    uint32_t cover_log[COVER_RECORDS][2];
    int cover_stores;
    bool lit_store;              /* flash was written with the laser on */
    int queue[2];
    int light_ms;                /* time with laser light */
} sim_t;
extern sim_t sim;

void sim_reset(uint64_t seed);   /* power up with everything in order, flash as it was */
void sim_blank(void);            /* empty flash, as on a new board */
void sim_run(int ms);
void sim_lift_lid(void);         /* open and close it, as is needed on a new board */
void sim_command(const char *text);
void sim_command_from(const char *text, int port);
/* All text received since the last sim_clear, on both ports, and on one. */
extern char sim_log[1 << 20];
int sim_bytes(int port);
void sim_clear(void);
bool sim_saw(const char *text);
/* Last value of a number in the last line that has it, else NAN */
double sim_value(const char *name);
/* Called every simulated ms after the firmware ran */
extern void (*sim_hook)(void);
#endif
