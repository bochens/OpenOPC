/* Control of Trio's three lasers. This file and lasers.c decide when they may
 * be on.
 *
 * All three are class 3B. The cover switches cut the power of all three at
 * once, and each driver has two current limits. That works in hardware,
 * without this code. This code adds checks on top, and must never be the only
 * protection.
 *
 * lasers_tick runs every millisecond from a timer interrupt that nothing but
 * the COVER_OK interrupt can delay. The rest of the program only sends
 * requests.
 *
 * Two kinds of stop: after most of them a new command can start the lasers
 * again. A reading that a sound board can't give locks them, also through a
 * power cut, until someone has repaired the board and sends "laser unlock".
 */
#ifndef TRIO_LASERS_H
#define TRIO_LASERS_H
#include <stdbool.h>
#include <stdint.h>

enum { GREEN, RED, VIOLET, LASERS };

#define LASERS_FOCUS_MS 30000u
#define LASERS_AIM_MS 15000u
#define LASERS_TEST_MS 600000u
#define LASERS_POINTS 12          /* stored trap signals of each laser */

/* What each driver on the main board can do */
typedef struct {
    float full_ma, low_ma;        /* highest current with its FULL jumper on, off */
    float ma_per_v;               /* current for 1 V of setting, jumper on */
    float supply_v;               /* its supply, behind the electronic fuse */
    float shine_ma;               /* from here on every sound laser gives light. Also the current for aiming */
    float first_ma;               /* highest current before a trap signal is stored */
    float step_ma;                /* while the current rises */
    float reach_ma;               /* how far past the highest stored trap signal */
    float hold_up_ma, hold_down_ma; /* how far the trim may go */
} laser_driver_t;
extern const laser_driver_t laser_drivers[LASERS];

typedef enum {
    LASERS_NORMAL,                /* all checks */
    LASERS_FOCUS,                 /* one laser, its FULL jumper off, 30 s. A camera replaces the sensors */
    LASERS_AIM,                   /* one laser at low power for one reading at the beam trap, then off by itself.
                                   * A gauge pin in the beam scatters light and may hide the trap, so the stray
                                   * light and the trap are not judged */
    LASERS_TEST,                  /* resistors in place of the lasers. Refuses if a temperature sensor is plugged in */
} lasers_mode_t;

typedef enum {
    LASERS_OFF,
    LASERS_CUT_TEST,              /* cover open: enable line high, and nothing may get power */
    LASERS_CHECK,                 /* enable line low, checking all lines */
    LASERS_ARM,                   /* enable line high, all settings zero */
    LASERS_RAMP,
    LASERS_ON,
} lasers_state_t;

/* Why the lasers are off. Keep the texts in lasers.c in step. */
typedef enum {
    WHY_NOT_STARTED,
    WHY_STOPPED,                  /* by command */
    WHY_READ,                     /* the one reading for aiming is done */
    WHY_TIME_UP,
    WHY_COVER_OPEN,               /* seen before starting */
    WHY_INTERLOCK,                /* a switch opened while on */
    WHY_SWITCHES_UNSEEN,          /* both must be seen open first, with the cut-off test passed */
    WHY_JUMPER_OFF,               /* asked for more than that allows */
    WHY_JUMPER_ON,                /* focus needs it off */
    WHY_TEMP_SENSOR,
    WHY_TEMP_RANGE,
    WHY_REAL_LASER,               /* test, but a temperature sensor is there */
    WHY_STRAY_LIGHT,
    WHY_NO_SAMPLES,               /* the data processor went silent */
    WHY_TRAP,                     /* trap signal far from what was stored */
    WHY_LOW_SUPPLY,               /* too low, or the plug was pulled */
    /* from here on: locked */
    WHY_LOCKS,
    WHY_LINE_STUCK = WHY_LOCKS,   /* a cover line is high with the enable line low */
    WHY_POWER_STUCK,              /* a laser has power with the enable line low, or the cover open */
    WHY_CLAMP,                    /* the clamps that hold the settings at zero */
    WHY_FAULT_LINE,               /* an electronic fuse reports a fault */
    WHY_SUPPLY,                   /* a laser's supply is off by 1 V */
    WHY_CURRENT_AT_ZERO,
    WHY_CURRENT,                  /* not what was asked for */
    WHY_COUNT
} lasers_why_t;

typedef struct {
    float limit_ma[LASERS];
    int points[LASERS];           /* stored trap signals, rising current */
    float point_ma[LASERS][LASERS_POINTS], point_v[LASERS][LASERS_POINTS];
    float stray_ma[LASERS], stray; /* steady light on the sensors at these currents. 0: none stored */
    bool hold_light;
} lasers_cfg_t;

typedef struct {
    bool cover_ok, cover_mid;
    bool clamped;                 /* CLAMP_MON high: the settings are held at zero */
    bool fuse_ok[LASERS];         /* G/R/V_FLT high */
    float current_ma[LASERS];     /* from IMON */
    float laser_v[LASERS];        /* from VMON: supply behind the electronic fuse */
    float temp_ratio[LASERS];     /* TEMP / supply */
    float input_v;                /* from the plug */
    float trap_v;                 /* trap photodiode, on one scale for both ranges */
    bool trap_full;               /* it is at the end of its range */
    bool samples_alive;           /* the data processor delivers */
    float stray;                  /* steady light on all sensors, from the data processor */
} lasers_in_t;

typedef struct {
    bool enable;                  /* LASER_EN */
    float set_v[LASERS];
    bool steady;                  /* all lasers at their normal light: particles may be counted */
} lasers_out_t;

typedef struct {
    lasers_cfg_t cfg;
    /* written by the main program, read by the tick */
    volatile bool start_request, stop_request, unlock_request, store_request, cover_dropped;
    volatile float request_ma[LASERS];
    volatile lasers_mode_t request_mode;
    /* owned by the tick */
    volatile lasers_state_t state;
    volatile lasers_why_t why;
    volatile int why_laser;       /* GREEN to VIOLET, or -1 if it isn't about one */
    volatile lasers_why_t locked; /* WHY_NOT_STARTED: not locked. The main program keeps it in flash */
    volatile uint32_t stops;
    volatile bool must_see_open;  /* kept in flash too */
    volatile bool seen_open;      /* both switches were, and the cut-off test passed */
    volatile float current_ma[LASERS], temp_c[LASERS];
    volatile float trim_ma[LASERS];
    volatile float light[LASERS]; /* trap signal / stored signal, NAN if unknown */
    volatile bool light_odd[LASERS]; /* too far from the stored signal to act on */
    volatile bool store_done;     /* probe_ma and probe_v hold a new reading of each laser that is on */
    float probe_ma[LASERS], probe_v[LASERS]; /* the last readings with one laser alone */
    volatile bool jumper_on[LASERS];
    lasers_mode_t mode;
    float target_ma[LASERS];
    float set_ma[LASERS];         /* as the current with the jumper on would be */
    float expect_ma[LASERS];      /* the setting reaches the driver slowly */
    bool jumper_known[LASERS];
    uint32_t t, total_ms, off_ms, open_ms, shut_ms, lost_ms;
    uint32_t bad_ms[WHY_COUNT], wrong_ms[LASERS], high_ms[LASERS], supply_ms[LASERS], fuse_ms[LASERS];
    uint32_t stray_ms, trap_ms;
    int cut_fails;
    lasers_why_t cut_why;
    bool tested;                  /* the cut-off, since the cover was last taken off */
    bool untested;                /* the cover was off, but not long enough for the test */
    float dark_v, probe_sum, trap_ref, stray_dark, stray_fast, stray_slow;
    uint32_t probe_t, probe_wait, stray_t;
    bool stray_known;             /* stray_slow holds for the present currents */
    int probing, next_probe, left_to_store; /* probing: the laser that is alone now, or -1 */
    bool probe_full;
} lasers_t;

/* must_see_open and locked: as remembered from before the power-up. The caller
 * clears must_see_open, with the lasers off, once seen_open is true and that
 * has been stored. */
void lasers_init(lasers_t *l, const lasers_cfg_t *cfg, bool must_see_open, lasers_why_t locked);

/* Ask to start, or to change the currents while on in the same mode. 0 keeps a
 * laser dark. Returns NULL if accepted, else why not. Accepted is not started:
 * either the state goes to on, or stops counts up and why tells the reason. */
const char *lasers_start(lasers_t *l, lasers_mode_t mode, const float ma[LASERS]);
void lasers_stop(lasers_t *l);
/* After a repair. Returns NULL, or that nothing is locked. */
const char *lasers_unlock(lasers_t *l);
/* Read each laser alone now. When store_done is true, lasers_store_point keeps
 * the readings. */
const char *lasers_read_trap(lasers_t *l);
const char *lasers_store_point(lasers_cfg_t *c, int k, float ma, float v);
/* Keep the steady light of now. A later start at these currents is compared with it. */
const char *lasers_store_stray(lasers_cfg_t *c, const lasers_t *l);
/* Call from the COVER_OK interrupt, after dropping LASER_EN. */
void lasers_cover_interrupt(lasers_t *l);

void lasers_tick(lasers_t *l, const lasers_in_t *in, lasers_out_t *out);

const char *lasers_why_text(lasers_why_t w);
const char *lasers_state_text(lasers_state_t s);
extern const char *const laser_names[LASERS];
#endif
