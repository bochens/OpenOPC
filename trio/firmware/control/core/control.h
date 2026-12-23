/* Trio's control processor: ties lasers, pump, violet sensor supply and air
 * sensors together, and reports to the counter over the link.
 *
 * Contexts, highest priority first:
 *   control_cover_interrupt   from COVER_OK, after LASER_EN went low
 *   control_ms                every ms, from a timer interrupt
 *   control_byte, control_poll   the main loop
 */
#ifndef TRIO_CONTROL_H
#define TRIO_CONTROL_H
#include "lasers.h"

#define CONTROL_VERSION "0.1"
#define COMMAND_MAX 80

void control_init(void);
/* The board fills in everything but samples_alive and stray. */
void control_ms(lasers_in_t *in, lasers_out_t *out);
void control_cover_interrupt(void);
void control_byte(uint8_t from_counter);
void control_poll(void);
/* Changes line. Public for the tests; the link calls it. */
void control_command(char *line);
#endif
