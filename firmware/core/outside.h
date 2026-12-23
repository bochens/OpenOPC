/* The temperature and humidity sensor outside the box, a Sensirion SHT3x or
 * SHT4x on a cable. It has two wires of its own, so a damaged cable can't stop the sensors
 * inside. The processor moves these wires one step at a time, at 50 kHz or less.
 * The instrument works without the sensor. */
#ifndef OPC_OUTSIDE_H
#define OPC_OUTSIDE_H
#include <stdbool.h>

/* From the board. A wire is let go to go high, or pulled low. */
typedef enum { WIRE_CLOCK, WIRE_DATA } wire_t;
void board_wire(wire_t w, bool high);
bool board_wire_high(wire_t w);
void board_wire_wait(void);        /* 10 us or more */

/* Takes the reading asked for last time and asks for the next one. Call it once
 * a second. It takes 3 ms, or 6 ms without a good reading. It finds out by itself
 * which of the two sensors it has. False: no sensor, or no good reading. */
bool outside_read(float *temp_c, float *humidity);
#endif
