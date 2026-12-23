/* The instrument: ties detector, laser, pump and sensors together.
 *
 * Three contexts call in, highest priority first:
 *   instrument_ms       every ms, from a timer interrupt
 *   instrument_samples  every 1024 samples, from the converter's interrupt
 *   instrument_poll     the main loop, also instrument_command
 */
#ifndef OPC_INSTRUMENT_H
#define OPC_INSTRUMENT_H
#include "capture.h"
#include "laser.h"

#define FIRMWARE_VERSION "0.1"
#define COMMAND_MAX 80

void instrument_init(void);
void instrument_samples(const uint16_t *hi, const uint16_t *lo);
/* The board fills in the pins and converter readings of in. */
void instrument_ms(laser_in_t *in, laser_out_t *out);
void instrument_cover_interrupt(void);
void instrument_poll(void);
void instrument_command(char *line);
#endif
