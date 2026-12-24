/* The fan that cools the lasers' heat sink and the charger. */
#ifndef TRIO_COOLING_H
#define TRIO_COOLING_H
#include <stdbool.h>

#define FAN_LEAST 0.4f            /* share of full speed while it has to turn */
#define FAN_COOL_C 35.0f          /* up to here the least is enough */
#define FAN_HOT_C 48.0f           /* from here on full speed */
#define FAN_STUCK_RPM 800.0f
#define FAN_START_S 3.0f          /* it gets this long to turn */

typedef struct {
    float share;                  /* what is asked for: 0 = off, 1 = full */
    float rpm;
    float slow_s;                 /* how long it has been asked to turn and didn't */
    float good_s;
    bool blocked;                 /* stays until fan_forgive */
} fan_t;

void fan_init(fan_t *f);
void fan_forgive(fan_t *f);
/* Every 0.1 s. needed: lasers, pump or charger are on, or about to be. hottest_c: NAN if
 * unknown, which asks for full speed. pulses: two for each turn, since the last call. */
void fan_tick(fan_t *f, bool needed, float hottest_c, int pulses, float dt);
bool fan_turns(const fan_t *f);   /* it has turned well for a second */
#endif
