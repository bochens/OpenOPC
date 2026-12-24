/* The charger on the power board (BQ25798), bit by bit on its two wires. */
#ifndef SIM_POWER_H
#define SIM_POWER_H
#include "wires.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool fitted, external;
    float volts, amps;
    uint32_t watchdog_ms;         /* since it was last reset */
    int others;                   /* writes that change how it charges */
} charger_t;
extern charger_t charger;
void charger_reset(void);         /* charging at 1 A, 15.6 V */
void charger_ms(void);
bool charger_may(void);           /* charging is allowed */
void charger_wire(wire_t w, bool high);
bool charger_level(wire_t w);
#endif
