/* A simulated OpenOPC Micro: boards, laser, switches, fan, air and memory card.
 * It implements board_api.h, so the real instrument code runs on it unchanged. */
#ifndef SIM_BOARD_H
#define SIM_BOARD_H
#include "board_api.h"
#include "cover_log.h"
#include "sim_card.h"
#include "sizing.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum { LOAD_LASER, LOAD_NOTHING, LOAD_RESISTOR } load_t;

typedef struct {
    /* the world: change these at any time */
    bool loop;                   /* closed by the host */
    bool trap, front, rear;      /* switches closed */
    bool jp1;                    /* jumper fitted */
    load_t load;
    float laser_c;               /* warmth of the laser and its holder */
    float threshold_25;          /* laser threshold at 25 C, mA */
    float mw_per_ma;
    float glow_mw_per_ma;        /* weak light below the threshold */
    float trap_v_per_mw;         /* photodiode at the trap. 0: its wire is broken */
    float current_error;         /* driver gives this times the setting */
    float imon_error;            /* and the reading is this times the current */
    float jp1_error;             /* added to the JP1 voltage */
    float leak_ma;               /* flows whatever is set */
    int ok_line, mid_line, loop_line; /* -1 works, 0 or 1 stuck there */
    float ntc_ratio;             /* not 0: this instead of the thermistor */
    float stray_na;              /* at 7.5 mW */
    float supply_v;
    bool fan_turns;
    float wind;                  /* air speed, 1 = as designed */
    bool samples_stop;
    bool quiet_signal;           /* constant detector level: runs faster */
    bool air_sensor, thermistor;
    float air_c, board_c;        /* the board warms the thermistor by 0.13 / 1.13 of its own extra warmth */
    bool crystal;                /* of the battery-backed clock */
    bool power_up;               /* how the last start came about */
    int listening;               /* ports that somebody reads */
    int rate[2];                 /* bytes per ms from its 8 KB queue: serial, USB. 0 = no limit */
    int flash_trouble;           /* 1: writes fail. 2: power fails during the write */
    /* particles */
    double per_cm3, um;          /* um = 0: many sizes */
    double largest_um;
    particles_t kind;
    double noise;                /* 1 = as designed */
    /* what the board does */
    bool enable, set_connected;
    float set_v, filter_v, current_ma, mw;
    bool arm;                    /* LASER_ARM: enable and all switches */
    bool fan_on;
    float speed;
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

/* The battery-backed clock, in seconds since 1970, 0: not set. It goes on
 * through sim_reset. */
extern uint32_t sim_clock;

void sim_reset(uint64_t seed);   /* power up with everything in order, flash as it was */
void sim_blank(void);            /* empty flash, as on a new board */
void sim_run(int ms);
void sim_lift_cover(void);       /* off and on, as is needed on a new board */
double sim_random(void);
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
/* Called every ms while the program waits for the memory card */
extern void (*sim_in_card_wait)(void);
/* Three converter signals with particles, count samples of 1 us */
void sim_signal(uint16_t *hi, uint16_t *lo, uint16_t *big, int count);
#endif
