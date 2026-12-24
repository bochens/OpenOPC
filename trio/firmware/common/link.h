/* The serial link between Trio's two processors, 1 Mbit/s each way.
 *
 * The control processor (STM32G474) runs lasers, pump, air sensors, supplies
 * and the clock. The counter (STM32N657) reads the light sensors, counts, and
 * talks to USB and the memory card. Both use this file.
 *
 * A packet is: 0xA5, type, length (2 bytes, low first), payload, CRC-16 (low
 * first). A damaged packet is dropped. Nothing is repeated: numbers come again
 * soon, and a host sees that an answer is missing.
 */
#ifndef TRIO_LINK_H
#define TRIO_LINK_H
#include <stdbool.h>
#include <stdint.h>

#define LINK_MAX 1900             /* longest payload */
#define LINK_EXTRA 6              /* bytes around it */
#define LINK_VERSION 3u           /* change it when a payload changes */

typedef enum {
    /* counter to control */
    LINK_SENSORS = 'S',           /* link_sensors_t, every 10 ms */
    LINK_COMMAND = 'C',           /* text: a command line from the host */
    /* control to counter */
    LINK_AIR = 'A',               /* link_air_t, every 100 ms */
    LINK_LINE = 'L',              /* text: a line for the host and the card */
    LINK_CLOSE = 'X',             /* nothing inside: the supply is failing, close the card's file */
    LINK_GUIDE = 'G',             /* link_guide_t, every 100 ms */
    /* both ways */
    LINK_CALIBRATION = 'K',       /* link_calibration_t. The control processor stores it, and sends it every second */
} link_type_t;

typedef struct {
    uint32_t version;
    uint32_t samples;             /* rises while the converters run */
    float stray;                  /* steady light on the plain sensors, share of their range. The highest */
    float violet;                 /* the same for the violet sensor */
} link_sensors_t;

/* Reasons not to trust the numbers, one bit each */
enum {
    AIR_SPEED_OFF = 1,            /* air speed off by more than 3% */
    AIR_NO_PRESSURE = 2,          /* the nozzle's pressure sensor doesn't answer */
    AIR_NO_FLOW = 4,              /* the sample flow is unknown */
    AIR_NO_WEATHER = 8,           /* a typical air pressure is assumed */
    AIR_PUMP_HIGH = 16,           /* little left to hold the speed: filters are filling up */
    AIR_LIGHT_ODD = 32,           /* a laser's trap signal is far from the stored one */
    AIR_LIGHT_UNKNOWN = 64,       /* no trap signal stored for these currents */
    AIR_VIOLET_OFF = 128,         /* the violet sensor's supply isn't right */
    AIR_NOT_CALIBRATED = 256,
    AIR_CLOCK_UNSET = 512,
    AIR_SPEED_FAR = 1024,         /* off by more than 10% for over a second: no flight times, doubtful counts */
    AIR_NO_OUTSIDE = 2048,        /* the sensor outside the box doesn't answer: no temperature and humidity */
    AIR_NO_PUMP_TEMP = 4096,
    AIR_BATTERY_LOW = 8192,
};

/* What the buttons, the radio and the screen need to know, one bit each */
enum {
    STATE_PERMIT = 1,             /* a press of button 1 allows a start by command */
    STATE_EXTERNAL = 2,           /* power from the plug */
    STATE_CHARGING = 4,
    STATE_FAULT = 8,
    STATE_BUSY = 16,              /* lasers or pump are on, or about to be */
};

typedef struct {
    uint32_t version;
    uint32_t unix_s;              /* 0 if the clock was never set */
    uint32_t flags;
    uint32_t measuring;           /* 1: results are wanted. TRIG says when each moment counts */
    float speed;                  /* air speed at the lasers / design speed */
    float sample_cm3_s;           /* NAN if unknown */
    float temp_c, pressure_pa, humidity; /* outside, except the pressure */
    float laser_ma[3], light[3];  /* light: share of the stored one, NAN if unknown */
    float violet_v;
    float interval_s;             /* seconds per result */
    float raw;                    /* keep the raw signals of one in this many particles, 0 = none */
    float density;                /* g/cm3, see results.h of the counter */
    uint32_t state;
    float starts_in_s;            /* over 0: the lasers come on after this. Warn with light and words */
    float inside_c, fan_rpm;
    float battery, minutes;       /* percent, and time left. NAN if unknown or not on battery */
} link_air_t;

/* The guided steps of calibration. The control processor does the work and
 * keeps what is done, the counter shows it. */
enum { PIN_BLANK, PIN_HEIGHT, PIN_CENTRE, PINS };
enum { GUIDE_IDLE, GUIDE_WORKING, GUIDE_DONE, GUIDE_FAILED };
enum { GUIDE_AIM = 1, GUIDE_FLOW };

#define AIM_BIT(laser, pin) (1u << (2 * (laser) + (pin) - 1)) /* pin: height or centre */
enum {
    DONE_AIM = 63,
    DONE_FLOW = 64,
    DONE_SPHERES = 128,           /* numbers from test spheres are stored */
    DONE_CHECKED = 256,           /* and a second run with spheres agrees */
};

/* Good shares of the light that passes the pin: AIM_EDGE to 1 - AIM_EDGE. The sheets are thin and wide, so the height
 * goes from dark to full within 25 um, while the centre pin reads like a ruler. */
#define AIM_EDGE(pin) ((pin) == PIN_HEIGHT ? 0.10f : 0.35f)
#define AIM_FAR 0.15f             /* the centre is off by 3 nudges or more: that may tilt the height */
enum { TURN_HOUR, TURN_HALF, TURN_NUDGE, TURN_FRONT, TURNS }; /* how far to turn for the height, smaller each time it went past */
#define FLOW_CM3_MIN 126.0f
#define FLOW_SHARE 0.1f

typedef struct {
    uint32_t version;
    uint32_t job;                 /* GUIDE_AIM or GUIDE_FLOW: what the rest is about. 0: nothing since the start */
    uint32_t state;               /* GUIDE_IDLE and on */
    uint32_t laser, pin;
    float share;                  /* light at the beam trap / light with the blank pin */
    uint32_t turn;                /* TURN_HOUR and on: how far to turn next */
    uint32_t was_far;             /* the centre was far off in this step */
    float flow, speed;            /* cm3/min, and air speed / design speed */
    uint32_t passed;
    uint32_t have_ref;            /* one bit for each laser: its light with the blank pin is stored */
    uint32_t done;                /* DONE_AIM and on */
    uint32_t aim_step;            /* the aiming step to go on with after a power cut: 1 + PINS x laser + pin, 0: none */
} link_guide_t;

typedef struct {
    uint32_t version;
    uint32_t done;                /* to the control processor: DONE_SPHERES to store all this, DONE_CHECKED if it only agreed */
    float gap[2];                 /* real / calculated flight time, green to red and red to violet: the spacing of the sheets */
    float gain[3][6];             /* real / calculated brightness: colour, sensor */
    float sphere_um;              /* the spheres it came from */
} link_calibration_t;
bool link_calibration_ok(const link_calibration_t *c);

typedef struct {
    uint32_t n;                   /* bytes of the packet so far */
    uint32_t bad;                 /* packets dropped */
    uint8_t type;
    uint16_t length;
    uint8_t data[LINK_MAX + 1];   /* the payload, with a 0 behind it */
    uint16_t crc, got;
} link_t;

/* Takes one byte. Returns the type once a whole good packet is in data, else 0. */
int link_feed(link_t *l, uint8_t byte);
/* Builds a packet in out, which needs n + LINK_EXTRA bytes. Returns its length,
 * or 0 if n is too long. */
int link_pack(uint8_t *out, link_type_t type, const void *data, int n);
/* True and a copy if the packet is a struct of this size and version. */
bool link_struct(const link_t *l, void *to, uint32_t size);
#endif
