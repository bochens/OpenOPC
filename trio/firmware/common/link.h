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
#define LINK_VERSION 2u           /* change it when a payload changes */

typedef enum {
    /* counter to control */
    LINK_SENSORS = 'S',           /* link_sensors_t, every 10 ms */
    LINK_COMMAND = 'C',           /* text: a command line from the host */
    /* control to counter */
    LINK_AIR = 'A',               /* link_air_t, every 100 ms */
    LINK_LINE = 'L',              /* text: a line for the host and the card */
    LINK_CLOSE = 'X',             /* nothing inside: the supply is failing, close the card's file */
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
