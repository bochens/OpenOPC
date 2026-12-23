/* Laser control. This file and laser.c decide when the laser may be on.
 *
 * The laser is class 3B. The cover switches, the beam trap switch and the
 * current limit work in hardware without this code. This code adds checks on
 * top of them, and must never be the only protection.
 *
 * laser_tick runs every millisecond from a timer interrupt that nothing but
 * the COVER_OK interrupt can delay. The rest of the firmware only sends
 * requests. Written for main board r4.
 */
#ifndef OPC_LASER_H
#define OPC_LASER_H
#include <stdbool.h>
#include <stdint.h>

#define LASER_HW_MAX_MA 150.0f     /* JP1 on, set by R26 */
#define LASER_LOW_MAX_MA 70.0f     /* JP1 off, set by R26 + R43 (70.9) */
#define LASER_FOCUS_MAX_MA 71.0f   /* asked for by the laser safety guide */
#define LASER_DEFAULT_LIMIT_MA 130.0f
#define LASER_MAX_MW 90.0f         /* highest measured power to accept */
#define LASER_LEAST_MW 40.0f       /* less above 130 mA is a typing mistake, such as watts */
#define LASER_MIN_MA 25.0f         /* the jumper is recognised at this current */
#define LASER_TEMP_MIN_C 0.0f
#define LASER_TEMP_MAX_C 60.0f
#define LASER_FOCUS_MS 30000u
#define LASER_TEST_MS 600000u

typedef enum {
    LASER_MODE_NORMAL,  /* all checks */
    LASER_MODE_FOCUS,   /* up to 71 mA with JP1 off, stops after 30 s, ignores
                           stray light because a camera replaces the mirror */
    LASER_MODE_TEST,    /* a resistor in place of the laser: refuses to run if
                           the laser's temperature sensor is plugged in */
} laser_mode_t;

typedef enum {
    LASER_OFF,
    LASER_CHECK,        /* enable line low, checking the switch lines */
    LASER_ARM,          /* enable line high, current setting zero */
    LASER_RAMP,         /* current rising in steps */
    LASER_JUMPER,       /* waiting for the JP1 voltage */
    LASER_ON,
} laser_state_t;

/* Why the laser is off. Keep laser_reason_text in step. */
typedef enum {
    LASER_NOT_STARTED,
    LASER_STOPPED,        /* by command */
    LASER_TIME_UP,        /* end of focus or test time */
    LASER_COVER_OPEN,     /* seen before starting */
    LASER_INTERLOCK,      /* COVER_OK dropped: cover opened or trap missing */
    LASER_SWITCH_STUCK,   /* a switch did not open with the cover */
    LASER_LINE_STUCK,     /* COVER_OK high while LASER_EN is low */
    LASER_CURRENT_AT_ZERO,/* current flows with the setting at zero */
    LASER_CURRENT_HIGH,
    LASER_CURRENT_WRONG,  /* does not match the setting */
    LASER_JUMPER_UNCLEAR, /* the two ways of reading JP1 disagree */
    LASER_JUMPER_OFF,     /* asked for more than JP1 off allows */
    LASER_JUMPER_ON,      /* focus needs JP1 off */
    LASER_TEMP_SENSOR,    /* open or shorted */
    LASER_TEMP_RANGE,
    LASER_REAL_LASER,     /* test mode, but a temperature sensor is there */
    LASER_STRAY_LIGHT,    /* sudden change, or far too much */
    LASER_DETECTOR,       /* detector samples stopped arriving */
    LASER_TRAP,           /* trap reflection below half or above twice normal */
    LASER_NO_TRAP_CHOICE, /* above 71 mA, but not said if the photodiode is fitted */
    LASER_NO_TRAP_BASE,   /* more than 10 mA above the highest stored trap signal */
    LASER_REASONS
} laser_reason_t;

/* The optional photodiode that watches the reflection from the beam trap
 * glass. Whether it is fitted is always a setting, never a guess. */
typedef enum { MONITOR_UNDECIDED, MONITOR_FITTED, MONITOR_NOT_FITTED } monitor_t;
#define MONITOR_POINTS 9           /* 71 to 150 mA in steps of 10 */
#define LASER_NO_BASE_MAX_MA 71.0f /* highest current without a stored trap signal */
#define MONITOR_REACH_MA 10.0f     /* how far past the highest stored point */
/* Holding the light steady: how far the current may move from the one asked
 * for. The current limit holds as well. */
#define HOLD_UP_MA 10.0f
#define HOLD_DOWN_MA 20.0f
#define MONITOR_MIN_V 0.01f        /* weaker signals are too small to store */
#define MONITOR_TOP_V 3.0f         /* at the pin: the circuit is close to its end */

typedef struct {
    float limit_ma;       /* highest current for this diode */
    float stray_ref_na;   /* stray light stored at first setup, 0 = none */
    float stray_ref_ma;   /* laser current it was stored at */
    monitor_t monitor;
    int monitor_n;        /* stored trap signals, rising current */
    float monitor_ma[MONITOR_POINTS], monitor_v[MONITOR_POINTS];
    bool hold_light;      /* trim the current to keep the trap signal steady */
} laser_cfg_t;

typedef enum {
    HOLD_UNUSED,          /* off, or no stored signal for this current */
    HOLD_ADJUSTING,
    HOLD_STEADY,          /* within 2% of the stored signal */
    HOLD_AT_LIMIT,        /* the current can't go further */
    HOLD_ODD,             /* too far from the stored signal to act on */
} hold_t;

typedef struct {
    bool cover_ok, cover_mid;
    float current_ma;     /* LASER_IMON */
    float temp_ratio;     /* LASER_TEMP / supply */
    bool jp1_fresh;       /* jp1_v was read since want_jp1 went high */
    float jp1_v;
    float detector_na;    /* steady detector level, low-gain channel */
    bool detector_alive;
    float monitor_v;      /* trap photodiode, volts at the pin */
} laser_in_t;

typedef struct {
    bool enable;          /* LASER_EN */
    bool set_connected;   /* false: LASER_SET is disconnected, pulled to 0 V */
    float set_v;
    bool want_jp1;
} laser_out_t;

typedef struct {
    laser_cfg_t cfg;
    /* written by the main program, read by the tick */
    volatile bool start_request, stop_request, cover_dropped;
    volatile float request_ma;
    volatile laser_mode_t request_mode;
    /* owned by the tick */
    volatile laser_state_t state;
    volatile laser_reason_t reason;
    volatile uint32_t stops;      /* how often it went off, or failed to start */
    volatile bool jumper_on;
    volatile bool must_see_open;  /* both cover switches must be seen open first */
    volatile bool seen_open;      /* they were, since the last stop by the cover */
    volatile float current_ma, temp_c, stray_na, monitor_v; /* monitor: dark removed */
    volatile bool stray_drifted;  /* differs from the stored value */
    volatile hold_t hold;
    volatile float trim_ma;       /* added to target_ma to hold the light */
    volatile float light;         /* trap signal / stored signal, NAN if unused */
    laser_mode_t mode;
    float target_ma, scale;       /* scale: setting / current, 1 with JP1 on */
    float set_ma;                 /* setting, as the current JP1 on would give */
    uint32_t t, total_ms, open_ms, high_ms, wrong_ms, stray_ms, trap_ms;
    bool jumper_known;
    float dark_na, fast_na, slow_na, monitor_dark_v, light_v;
} laser_t;

/* must_see_open: as remembered from before the power-up. The caller clears
 * must_see_open, with the laser off, once seen_open is true and that has been
 * stored. */
void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open);

/* Ask to start, or to change the current while on in the same mode. Returns
 * NULL if accepted, else why not. Accepted is not started: watch the state. */
const char *laser_start(laser_t *l, laser_mode_t mode, float ma);
void laser_stop(laser_t *l);
/* Call from the COVER_OK interrupt, after dropping LASER_EN. */
void laser_cover_interrupt(laser_t *l);

void laser_tick(laser_t *l, const laser_in_t *in, laser_out_t *out);

/* Check a new limit for a diode. Above 130 mA the light at that current must
 * have been measured, in mW. Returns NULL if fine, else why not. */
const char *laser_check_limit(float ma, float mw);

/* Add or replace a stored trap signal, keeping the list sorted. */
const char *laser_store_monitor(laser_cfg_t *c, float ma, float v);

const char *laser_reason_text(laser_reason_t r);
const char *laser_state_text(laser_state_t s);
const char *laser_hold_text(hold_t h);
#endif
