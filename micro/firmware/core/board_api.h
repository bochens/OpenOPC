/* What the instrument code needs from the board. Implemented by board/ on the
 * real board, and by tests/sim_board.c in the tests. */
#ifndef BOARD_API_H
#define BOARD_API_H
#include "clock.h"
#include <stdbool.h>
#include <stdint.h>

uint32_t board_ms(void);

/* Three ways out: the serial lines on the host plug, USB, and the memory card.
 * Commands come from the first two. */
enum { PORT_SERIAL = 1, PORT_USB = 2, PORT_CARD = 4, PORT_ALL = 7 };
void board_port(int ports);       /* where board_write sends from now on */
/* Queue text on those ports. A port with too little room gets nothing of it.
 * Returns false if any of them missed it. */
bool board_write(const char *text, int len);
/* Bytes that board_write would take now on the serial lines and USB, whichever
 * is less. -1: nobody listens there. */
int board_write_room(void);

/* Settings memory */
const void *board_stored_config(void);
bool board_store_config(const void *data, uint32_t len);

/* Remember across power cuts whether the cover switches must be seen open.
 * Returns false if it could not be written. */
bool board_cover_needed(void);
bool board_store_cover_needed(bool needed);

/* True after the power came on. False after any other restart, such as one by
 * the watchdog. */
bool board_power_up(void);

void board_fan(bool on);
void board_light(bool on);
bool board_read_pressure(uint8_t raw[6]); /* BMP581. Asks for the next reading too */
float board_read_thermistor(void);    /* voltage at the pin / supply */

/* The battery-backed clock. False if it was never set, lost its battery, or
 * its crystal does not run. */
bool board_clock_read(date_t *d);
bool board_clock_write(const date_t *d);

/* These take between 3 and 30 us and are called from the main loop. */
float board_read_5v(void);
float board_read_jp1_v(void);

uint32_t board_lock(void);            /* hold off interrupts, for short copies */
void board_unlock(uint32_t key);
void board_laser_kill(void);          /* LASER_EN low and LASER_SET off, at once */
#endif
