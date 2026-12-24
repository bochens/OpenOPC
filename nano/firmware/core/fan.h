/* Holds the air speed by adjusting the fan. The fan has two wires and gives no
 * speed signal, and there is no flow sensor: a particle
 * crosses a sheet of light of known thickness, so the length of its scatter signal
 * gives its speed. */
#ifndef OPC_FAN_H
#define OPC_FAN_H
#include <stdbool.h>
#include <stdint.h>

#define FAN_MIN_V 2.0f
#define FAN_MAX_V 4.4f            /* the board's range is 1.9 to 4.5 V */
#define FAN_START_V 3.4f          /* until the air speed is known */
#define FAN_KICK_MS 1000u         /* FAN_MAX_V for this long gets a standing fan to turn */
#define FAN_OLD_S 60.0f           /* an air speed older than this may be wrong */
#define JET_MM2 0.2827f           /* hole of 0.6 mm: 1 m/s is 0.28 cm3/s */

/* Larger particles overshoot in the jet and cross the light up to 50% faster
 * than the air, so only smaller ones show the air speed. */
#define SPEED_TO_UM 1.5f

/* Lengths of scatter signals. Very long ones are kept apart: a few are two particles
 * at once, but if most are long, the air is slow. */
#define LONG_US 40.0f
typedef struct { float sum[2]; uint32_t n[2]; } scatter_t;
/* One scatter signal: its area divided by its height, in us */
void scatter_add(scatter_t *f, float width_us);
uint32_t scatter_count(const scatter_t *f);
float scatter_width(const scatter_t *f);  /* average, NAN if none */

typedef struct {
    float sheet_um;               /* thickness of the light, 1/e2 */
    float target;                 /* air speed, m/s */
    float volts;                  /* for the fan */
    float speed;                  /* m/s, NAN until enough scatter signals were seen */
    float age_s;                  /* since that was measured */
    scatter_t scatter;            /* being collected */
    float time_s;
} fan_t;

/* volts: where to start, until the scatter signals give the speed */
void fan_init(fan_t *f, float sheet_um, float target, float volts);
/* Call every 0.1 s while the laser is on and particles are counted. */
void fan_tick(fan_t *f, float dt);
/* Air speed from the average area / height of the scatter signals, in us */
float fan_speed(float sheet_um, float width_us);
bool fan_weak(const fan_t *f);    /* full voltage, and still too slow */
bool fan_unsure(const fan_t *f);  /* no air speed yet, or an old one */
#endif
