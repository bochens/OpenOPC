/* What counter.c needs from the board, besides these of Light's board_api.h:
 * board_ms, board_write and board_leds. */
#ifndef TRIO_COUNTER_BOARD_H
#define TRIO_COUNTER_BOARD_H
#include "board_api.h"
#include <stdbool.h>
#include <stdint.h>

/* To the control processor. Queues the whole packet, or returns false. */
bool board_send(const uint8_t *packet, int n);
/* Hand over what came in from the control processor and the computer, through
 * counter_link_byte and counter_host_byte. */
void board_receive(void);

/* One bit for each button that is pressed: 1, 2 and 4 */
unsigned board_buttons(void);
/* Starts to send a message to the screen, lowest bit first, and returns at
 * once. Until it is sent, the message must stay as it is, and every call
 * returns false. NULL: only ask whether it is sent. */
bool board_screen(const uint8_t *message, int n);
void board_screen_light(bool on);
#endif
