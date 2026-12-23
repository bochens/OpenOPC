/* Laser control for OpenOPC Nano. This file and laser.c decide when the laser
 * may be on.
 *
 * Treat the laser as class 3B when the module is open. The two lid switches,
 * the host's loop and the current limit (R35, R36) work in hardware without
 * this code. This code adds checks on top of them, and must never be the only
 * protection.
 *
 * laser_tick runs every millisecond from a timer interrupt that nothing but
 * the COVER_OK interrupt can delay. The rest of the firmware only sends
 * requests.
 *
 * The enable line runs from LASER_EN out to the host (the loop), back in, and
 * through switches SW1 and SW2 to the point COVER_OK. COVER_MID reads the line
 * before SW1, and COVER_MID2 reads it between the switches.
 */
#ifndef OPC_LASER_H
#define OPC_LASER_H
#include <stdbool.h>
#include <stdint.h>

#define LASER_R_MIN 1000.0f       /* R35 with R36 in parallel, ohm */
#define LASER_R_MAX 1500.0f       /* R36 empty: 22 mA at most */
#define LASER_TOP_MA 33.0f        /* above it the 5 V supply is too low */
#define LASER_MIN_MA 5.0f
/* The laser starts to give laser light at its threshold current, and each mA
 * more adds about 1 mW. Its warmth moves the threshold, by some 0.2 mA for each
 * degree. So the light is set in mA above the threshold. */
#define LASER_ABOVE_MA 5.0f       /* the usual light, 3.5 to 6 mW */
#define LASER_ABOVE_TOL_MA 1.0f
#define LASER_ABOVE_MAX_MA 6.5f   /* setup stops here */
/* Room above the stored current for a warmer laser: a little, and more for
 * each degree above the warmth at which it was stored. A laser that asks for
 * more than its warmth explains has another fault, and doesn't get it. */
#define LASER_WARM_MA 6.0f
#define LASER_SPARE_MA 1.5f
#define LASER_MA_PER_C 0.25f
#define LASER_THRESHOLD_MIN_MA 8.0f
#define LASER_THRESHOLD_MAX_MA 22.0f
#define LASER_TEMP_MAX_C 60.0f    /* processor, about as warm as the laser */
#define LASER_FOCUS_MA 8.0f       /* too little for laser light, about 20 mA */
#define LASER_FOCUS_MAX_MA 10.0f
#define LASER_FOCUS_MS 600000u
#define LASER_TEST_MS 600000u

typedef enum {
    LASER_MODE_NORMAL,  /* holds the light at its stored value, all checks */
    LASER_MODE_SETUP,   /* fixed current, to find the light to store. All
                           checks that need no stored value */
    LASER_MODE_FOCUS,   /* 8 mA for the focus gauge. Ignores stray light */
    LASER_MODE_TEST,    /* a 100 ohm resistor in place of the laser. Stops if
                           the laser's own photodiode gives a signal */
} laser_mode_t;

typedef enum {
    LASER_OFF,
    LASER_CHECK,        /* enable line low or let go, checking all lines */
    LASER_ARM,          /* enable line high, current setting zero */
    LASER_RAMP,         /* current rising in steps */
    LASER_ON,
} laser_state_t;

/* Why the laser is off. Keep the texts in laser.c in step. */
typedef enum {
    LASER_NOT_STARTED,
    LASER_STOPPED,        /* by command */
    LASER_TIME_UP,        /* end of focus or test time */
    LASER_LID_OPEN,       /* seen before starting */
    LASER_LOOP_OPEN,      /* same */
    LASER_INTERLOCK,      /* COVER_OK dropped: lid or loop opened */
    LASER_SWITCH_STUCK,   /* a switch did not open with the lid */
    LASER_LINE_STUCK,     /* a sense line reads what it can't */
    LASER_SUPPLY_STUCK,   /* the laser has 5 V while it is disabled */
    LASER_SUPPLY_MISSING, /* no 5 V although it is enabled */
    LASER_CURRENT_AT_ZERO,/* current flows with the setting at zero */
    LASER_CURRENT_HIGH,
    LASER_CURRENT_WRONG,  /* does not match the setting, or none flows */
    LASER_REAL_LASER,     /* test mode, but something gives light */
    LASER_TOO_WARM,
    LASER_STRAY_LIGHT,    /* sudden change, or far too much */
    LASER_STRAY_START,    /* far more than was stored at setup */
    LASER_DETECTOR,       /* detector samples stopped arriving */
    LASER_TOO_BRIGHT,     /* by its own photodiode */
    LASER_LIGHT_JUMPED,   /* that signal changed suddenly */
    LASER_LIGHT_WRONG,    /* that signal grows too fast or too slowly with the current */
    LASER_NO_LIGHT,       /* less than half of the stored light, or none where
                             there must be some */
    LASER_REASONS
} laser_reason_t;

/* The laser's own photodiode sits in its metal case and sees part of its light.
 * With 10 kohm it gives about 1.6 V at 5 mW, 0.7 to 2.2 V by the data sheet. */
#define LIGHT_MIN_V 0.4f
#define LIGHT_MAX_V 2.4f          /* 1.3 times this still fits the converter */

typedef struct {
    float ohm;            /* R35 with R36 in parallel, as fitted */
    /* stored together by the builder. ref_ma = 0: nothing stored */
    float ref_ma;         /* laser current */
    float ref_c;          /* warmth of the processor */
    float threshold_ma;   /* current at which laser light began */
    float light_v;        /* signal of the laser's own photodiode, 100% light */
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
    bool cover_ok, cover_mid, cover_mid2;
    /* The two switches one by one. Read only when want_lid was set. */
    bool lid_fresh, sw1_open, sw2_open;
    float current_ma;     /* LASER_IMON */
    float supply_v;       /* the laser's switched 5 V, from LASV_MON */
    float monitor_v;      /* the laser's own photodiode, volts at the pin */
    float temp_c;         /* processor */
    float detector_na;    /* steady detector level, low-gain channel */
    bool detector_alive;
} laser_in_t;

/* What to do with the pin LASER_EN. Let go, resistors pull the line low, and
 * COVER_MID can show an open switch. */
typedef enum { LINE_LOW, LINE_LET_GO, LINE_HIGH } laser_line_t;

typedef struct {
    laser_line_t line;
    bool set_connected;   /* false: LASER_SET is disconnected, pulled to 0 V */
    float set_v;
    bool want_lid;        /* read the two switches before the next tick */
} laser_out_t;

typedef struct {
    laser_cfg_t cfg;
    /* written by the main program, read by the tick */
    volatile bool start_request, stop_request, cover_dropped;
    volatile bool lid_unsaved;    /* must_see_open is not in flash yet: don't start */
    volatile float request_ma;
    volatile laser_mode_t request_mode;
    /* owned by the tick */
    volatile laser_state_t state;
    volatile laser_reason_t reason;
    volatile uint32_t stops;      /* how often it went off, or failed to start */
    /* The lid was opened, but only one switch was seen to open. The laser
     * stays off until one opening shows both. */
    volatile bool must_see_open;
    volatile bool lid_open;       /* at the last look */
    volatile float current_ma, stray_na, monitor_v; /* monitor: dark removed */
    volatile bool stray_drifted;  /* differs from the stored value */
    volatile hold_t hold;
    volatile float light;         /* share of the stored light, NAN if unused */
    volatile float threshold_ma, slope; /* from the last rise, NAN if unknown */
    laser_mode_t mode;
    float target_ma, set_ma, temp_c;
    uint32_t t, total_ms, look_ms, high_ms, wrong_ms, stray_ms, bright_ms, jump_ms, warm_ms, dark_ms;
    bool opening, seen1, seen2, saw1, saw2;
    float dark_na, slow_na, monitor_dark_v, light_v, light_slow_v;
    float n, sx, sy, sxx, sxy;    /* straight line through signal against current */
} laser_t;

/* must_see_open: as remembered from before the power-up. */
void laser_init(laser_t *l, const laser_cfg_t *cfg, bool must_see_open);

/* Ask to start. ma is used by LASER_MODE_SETUP and LASER_MODE_TEST only.
 * While on in setup, it changes the current. Returns NULL if accepted, else why
 * not. Accepted is not started: watch the state. */
const char *laser_start(laser_t *l, laser_mode_t mode, float ma);
void laser_stop(laser_t *l);
/* Call from the COVER_OK interrupt, after dropping LASER_EN. */
void laser_cover_interrupt(laser_t *l);

void laser_tick(laser_t *l, const laser_in_t *in, laser_out_t *out);

/* Highest current that the fitted resistors can give, in mA */
float laser_hardware_ma(float ohm);
/* Highest current this firmware will ever set, and at a given warmth */
float laser_limit_ma(const laser_cfg_t *c);
float laser_limit_at_ma(const laser_cfg_t *c, float temp_c);
/* Store today's light as 100%, in c. The laser must be on in setup mode.
 * Returns NULL if done, else why not. */
const char *laser_store(const laser_t *l, laser_cfg_t *c);
/* Whether stored values make sense */
bool laser_cfg_ok(const laser_cfg_t *c);

const char *laser_reason_text(laser_reason_t r);
const char *laser_state_text(laser_state_t s);
const char *laser_hold_text(hold_t h);
#endif
