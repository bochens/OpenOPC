/* The rules for wireless. The radio is a chip of its own on a serial line, and
 * whatever it says is treated as coming from a stranger: only the few commands
 * below get through, letter by letter as written here. A start also needs the
 * press of button 1 that the control processor checks itself.
 *
 * The radio is off after power-up. It is switched on at the instrument: over
 * USB, or with button 3 on the page "Wireless" once a password was set. */
#ifndef TRIO_RADIO_H
#define TRIO_RADIO_H
#include "pages.h"
#include <stdbool.h>
#include <stdint.h>

#define PASSWORD_LEAST 12
#define PASSWORD_MOST 63       /* as many as WPA2 takes */

void radio_init(void);
/* May this line from the radio go to the control processor? */
bool radio_allows(const char *line);
/* A line that begins with "wireless", from USB only. Returns what is wrong, or NULL. */
const char *radio_command(const char *line);
/* Button 3 on its page. Returns what is wrong, or NULL. */
const char *radio_switch(void);
/* A byte from the radio. Returns a whole line that may be passed on, else NULL. */
const char *radio_byte(char c);
/* Text for the radio: results and answers */
void radio_write(const char *text, int len);
radio_t radio_state(void);
#endif
