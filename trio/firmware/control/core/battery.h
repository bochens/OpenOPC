/* Trio's battery: four lithium cells in series behind a BQ25798 charger, which
 * also measures. The charger works without this program, which only forbids
 * charging while the fan stands still. A circuit of its own
 * cuts the power off at about 11.2 V. This code stops the instrument earlier,
 * so that the file on the card is closed. */
#ifndef TRIO_BATTERY_H
#define TRIO_BATTERY_H
#include <stdbool.h>
#include <stdint.h>

#define CHARGER_ADDR 0x6B
#define BATTERY_WH 75.0f
#define BATTERY_EMPTY_V 12.0f     /* under load. The instrument stops here */
#define BATTERY_LOW 10.0f         /* percent: a warning */

typedef struct {
    bool known;                   /* the charger answers with numbers that make sense */
    bool external;                /* power from the plug */
    bool charging;
    float volts, amps;            /* amps into the battery, negative while it delivers */
    float percent, minutes;       /* minutes: until the stop. NAN if unknown or on external power */
    bool empty;                   /* on battery, and below BATTERY_EMPTY_V for 3 s */
    /* private */
    float watts, empty_s;
    int silent;
} battery_t;

void battery_init(battery_t *b);
/* Once a second. Talks to the charger through wires.h, about 5 ms. */
void battery_poll(battery_t *b, bool may_charge, float dt);
bool battery_low(const battery_t *b);
/* Charge left in percent, from the voltage of one resting cell */
float battery_charge(float cell_v);
#endif
