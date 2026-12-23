/* What counter.c needs from the board, besides these of Light's board_api.h:
 * board_ms, board_write and board_leds. */
#ifndef TRIO_COUNTER_BOARD_H
#define TRIO_COUNTER_BOARD_H
#include "board_api.h"

/* To the control processor. Queues the whole packet, or returns false. */
bool board_send(const uint8_t *packet, int n);
/* Hand over what came in from the control processor and the computer, through
 * counter_link_byte and counter_host_byte. */
void board_receive(void);
#endif
