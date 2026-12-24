/* The temperature and humidity sensor outside the box, a Sensirion SHT3x or
 * SHT4x on a cable. It has two wires of its own, so a damaged cable can't stop the sensors
 * inside. The processor moves these wires one step at a time, at 50 kHz or less.
 * The instrument works without the sensor. */
#ifndef OPC_OUTSIDE_H
#define OPC_OUTSIDE_H
#include "wires.h"
#include <stdbool.h>

/* Takes the reading asked for last time and asks for the next one. Call it once
 * a second. It takes 3 ms, or 6 ms without a good reading. It finds out by itself
 * which of the two sensors it has. False: no sensor, or no good reading. */
bool outside_read(float *temp_c, float *humidity);
#endif
