/* Laser control for OpenOPC Micro. This file and laser.c decide when the laser
 * may be on.
 *
 * Treat the laser as class 3B when the instrument is open. Three switches (at
 * the light trap, and at the front and the rear of the cover) and the current
 * limit (R26, R43, jumper JP1) work in hardware without this code. This code
 * adds checks on top of them, and must never be the only protection.
 *
 * laser_tick runs every millisecond from a timer interrupt that nothing but
 * the COVER_OK interrupt can delay. The rest of the firmware only sends
 * requests.
 *
 * The enable line runs from LASER_EN through the trap switch, the front
 * switch and the rear switch to the point COVER_OK. COVER_MID reads the line
 * before the rear switch, where a resistor pulls it up. So with LASER_EN low,
 * COVER_MID is high only if the rear switch and one of the other two are open.
 * Which of those two it is can't be seen.
 */
#ifndef OPC_LASER_H
#define OPC_LASER_H
#include <stdbool.h>
#include <stdint.h>

#define LASER_HW_MAX_MA 35.0f     /* JP1 on, set by R26 */
#define LASER_LOW_MAX_MA 16.5f    /* JP1 off, set by R26 + R43 */
#define LASER_TOP_MA 34.0f        /* never set more than this */
#define LASER_MIN_MA 6.0f
/* Laser light begins at the threshold current, 5 to 20 mA by the data sheet.
 * Each mA more adds 0.4 to 1.0 mW, usually 0.75, and 10 mW is the most that
 * the diode may give. So 10 mA above its threshold is safe for every diode. */
#define LASER_ABOVE_MA 10.0f
#define LASER_ABOVE_LEAST_MA 8.5f
#define LASER_ABOVE_MAX_MA 10.5f  /* setup stops here */
#define LASER_THRESHOLD_MIN_MA 5.0f
#define LASER_THRESHOLD_MAX_MA 22.0f /* 20 at 25 C */
#define LASER_TEMP_MIN_C -5.0f    /* thermistor on the laser's holder */
#define LASER_TEMP_MAX_C 55.0f    /* the diode's case may have 60 */
#define LASER_FOCUS_MS 30000u
#define LASER_TEST_MS 600000u

typedef enum {
    LASER_MODE_NORMAL,  /* holds the light at its stored value, all checks */
    LASER_MODE_SETUP,   /* fixed current, to find the light to store. All
                           checks that need no stored value */
    LASER_MODE_FOCUS,   /* JP1 off, 16 mA at most, 30 s. Ignores stray light */
    LASER_MODE_TEST,    /* a resistor in place of the laser. Stops if there is
                           a thermistor, or light in the trap */
} laser_mode_t;

typedef enum {
    LASER_OFF,
    LASER_CHECK,        /* enable line low, checking all lines */
    LASER_ARM,          /* enable line high, current setting zero */
    LASER_RAMP,         /* current rising in steps */
    LASER_JUMPER,       /* waiting for the JP1 voltage */
    LASER_ON,
} laser_state_t;

/* Why the laser is off. Keep the texts in laser.c in step. */
typedef enum {
    LASER_NOT_STARTED,
    LASER_STOPPED,        /* by command */
    LASER_TIME_UP,        /* end of focus or test time */
    LASER_COVER_OPEN,     /* seen before starting */
    LASER_LOOP_OPEN,      /* the host's loop: seen before starting, or opened */
    LASER_LOOP_LINE,      /* LOOP_OK low although COVER_OK is high */
    LASER_INTERLOCK,      /* COVER_OK dropped: a switch opened */
    LASER_SWITCH_STUCK,   /* the switches must be seen open first */
    LASER_LINE_STUCK,     /* COVER_OK reads high with the line low */
    LASER_CURRENT_AT_ZERO,/* current flows with the setting at zero */
    LASER_CURRENT_HIGH,
    LASER_CURRENT_WRONG,  /* does not match the setting, or none flows */
    LASER_JUMPER_UNCLEAR, /* the two ways of reading JP1 disagree */
    LASER_JUMPER_OFF,     /* full current needs JP1 */
    LASER_JUMPER_ON,      /* focus needs JP1 off */
    LASER_REAL_LASER,     /* test mode, but there is a laser */
    LASER_TEMP_SENSOR,
    LASER_TEMP_RANGE,
    LASER_STRAY_LIGHT,    /* sudden change, or far too much */
    LASER_STRAY_START,    /* far more than was stored at setup */
    LASER_DETECTOR,       /* detector samples stopped arriving */
    LASER_TOO_BRIGHT,     /* too far above the threshold, or by the trap */
    LASER_LIGHT_JUMPED,   /* the trap's signal changed suddenly */
    LASER_LIGHT_WRONG,    /* it grows too fast or too slowly with the current */
    LASER_NO_LIGHT,       /* less than half of the stored light in the trap, or
                             none where there must be some */
    LASER_REASONS
} laser_reason_t;

/* A photodiode at the light trap (J12) sees the glint of the trap's black
 * glass: about 0.28 V on 10 kohm, but up to ten times that if the laser is
 * turned in its holder. So only a stored value can tell what is normal. It
 * shows that the light arrives in the trap. It does not protect eyes. */
#define LIGHT_MIN_V 0.10f
#define LIGHT_MAX_V 2.4f          /* 1.3 times this still fits the converter */

typedef struct {
    /* stored together by the builder. ref_ma = 0: nothing stored */
    float ref_ma;         /* laser current: the highest that normal use sets */
    float ref_c;          /* laser holder */
    float threshold_ma;   /* current at which laser light began */
    float light_v;        /* signal of the trap's photodiode, 100% light */
    float slope;          /* how much it grows, V per mA */
    float stray_na;       /* stray light on the detector */
} laser_cfg_t;

typedef enum {
    HOLD_UNUSED,
    HOLD_ADJUSTING,
    HOLD_STEADY,          /* within 2% of the stored light */
    HOLD_AT_LIMIT,        /* the current may not go higher */
} hold_t;

typedef struct {
    bool cover_ok, cover_mid, loop_ok;
    float current_ma;     /* LASER_IMON */
    float temp_ratio;     /* LASER_TEMP / supply */
    float monitor_v;      /* the trap's photodiode, volts at the pin */
    float detector_na;    /* steady detector level, low-gain channel */
    bool detector_alive;
    bool jp1_fresh;       /* jp1_v was read since want_jp1 went high */
    float jp1_v;
} laser_in_t;

typedef struct {
    bool enable;          /* LASER_EN */
    bool set_connected;   /* false: LASER_SET is disconnected, pulled to 0 V */
    float set_v;
    bool want_jp1;
} laser_out_t;

#define FIT_POINTS 5
typedef struct {
    laser_cfg_t cfg;
    /* written by the main program, read by the tick */
    volatile bool start_request, stop_request, cover_dropped, loop_fell;
    volatile float request_ma;
    volatile laser_mode_t request_mode;
    volatile bool must_see_open;  /* the cover switches must be seen open first */
    /* owned by the tick */
    volatile laser_state_t state;
    volatile laser_reason_t reason;
    volatile uint32_t stops;      /* how often it went off, or failed to start */
    volatile bool seen_open;      /* they were, since power-up or the last use */
    volatile float current_ma, temp_c, stray_na, monitor_v; /* monitor: dark removed */
    volatile bool jumper_on, jumper_known;
    volatile bool stray_drifted;  /* differs from the stored value */
    volatile hold_t hold;
    volatile float light;         /* share of the stored light, NAN if unused */
    volatile float threshold_ma, slope; /* from the last rise, NAN if unknown */
    laser_mode_t mode;
    float target_ma, set_ma;      /* laser current */
    float scale;                  /* setting / current, 1 with JP1 on */
    uint32_t t, total_ms, open_ms, high_ms, wrong_ms, stray_ms, bright_ms, jump_ms, dark_ms, loop_ms;
    float dark_na, slow_na, monitor_dark_v, light_v, light_slow_v, step_sum;
    float x[FIT_POINTS], y[FIT_POINTS]; /* the last steps: current, trap signal */
    int n;
} laser_t;

/* must_see_open: as remembered from before the power-up. The caller clears
 * must_see_open, with the laser off, once seen_open is true and that has been
 * stored. */
void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open);

/* Ask to start. ma is not used by LASER_MODE_NORMAL. While on in setup, it
 * changes the current. Returns NULL if accepted, else why not. Accepted is not
 * started: watch the state. */
const char *laser_start(laser_t *l, laser_mode_t mode, float ma);
void laser_stop(laser_t *l);
/* Call from the COVER_OK interrupt, after dropping LASER_EN. loop: LOOP_OK fell
 * too while LASER_EN was still high, so the host's loop opened and no switch. */
void laser_cover_interrupt(laser_t *l, bool loop);

void laser_tick(laser_t *l, const laser_in_t *in, laser_out_t *out);

/* Highest current that normal use or setup will set */
float laser_limit_ma(const laser_cfg_t *c);
/* Store today's light as 100%, in c. The laser must be on in setup mode.
 * Returns NULL if done, else why not. */
const char *laser_store(const laser_t *l, laser_cfg_t *c);
/* Whether stored values make sense */
bool laser_cfg_ok(const laser_cfg_t *c);

const char *laser_reason_text(laser_reason_t r);
const char *laser_state_text(laser_state_t s);
const char *laser_hold_text(hold_t h);
#endif
