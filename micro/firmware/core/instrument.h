/* The instrument: ties detector, laser, fan and memory card together.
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

#define FIRMWARE_VERSION "micro 0.1"
#define COMMAND_MAX 80

void instrument_init(void);
void instrument_samples(const uint16_t *hi, const uint16_t *lo, const uint16_t *big);
/* The board fills in the pins and converter readings of in. */
void instrument_ms(laser_in_t *in, laser_out_t *out);
/* loop: see laser_cover_interrupt */
void instrument_cover_interrupt(bool loop);
void instrument_poll(void);
/* port: PORT_SERIAL or PORT_USB, where the answer goes */
void instrument_command(char *line, int port);
/* Take the pulses out of their queue. A memory card can stay busy for longer
 * than the queue lasts, so its driver calls this while it waits. */
void instrument_drain(void);
/* For a command that came while the memory card was busy. A stop works at once
 * and drops the commands before it. The answers come later, when the card is
 * done. Call only if there is room. */
bool instrument_busy_room(void);
void instrument_busy_command(const char *line, int port);
#endif
