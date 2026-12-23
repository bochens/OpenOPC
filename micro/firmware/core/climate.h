/* Temperature and pressure of the air. The pressure sensor (Bosch BMP581) sits
 * on the board and is as warm as the board. A small thermistor sits at an
 * opening of the case, but the board warms it a little too. */
#ifndef MICRO_CLIMATE_H
#define MICRO_CLIMATE_H
#include <stdbool.h>
#include <stdint.h>

#define BMP_ADDR 0x46
#define BMP_ID 0x50

/* The first registers read are the three of the temperature, then three of the
 * pressure. False if there is no sound reading. */
bool bmp581_parse(const uint8_t b[6], float *temp_c, float *pa);

/* ratio: voltage at the pin / supply. 47k thermistor to the supply, 47k to
 * ground. NAN if it is open or shorted. */
float thermistor_c(float ratio);

/* The air's temperature. warmth: share of the board's warmth that reaches the
 * thermistor, see the setting board_warmth. */
float air_celsius(float thermistor, float board, float warmth);

/* The clock's battery takes 85 C at most and sits beside the 3.3 V regulator.
 * True from 75 C on, until the board is below 70 C again. */
bool too_hot(bool was, float board_c);
#endif
