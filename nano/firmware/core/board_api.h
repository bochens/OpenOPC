/* What the instrument code needs from the board. Implemented by board/ on the
 * real board, and by tests/sim_board.c in the tests. */
#ifndef BOARD_API_H
#define BOARD_API_H
#include <stdbool.h>
#include <stdint.h>

uint32_t board_ms(void);

/* Two ways out: the serial lines and USB, both on the host plug. Commands are
 * taken from both. */
enum { PORT_SERIAL = 1, PORT_USB = 2, PORT_BOTH = 3 };
void board_port(int ports);       /* where board_write sends from now on */
/* Queue text on those ports. A port with too little room gets nothing of it.
 * Returns false if any of them missed it. */
bool board_write(const char *text, int len);
/* Bytes that board_write would take now on all of them. -1: nobody listens. */
int board_write_room(void);

/* Settings memory */
const void *board_stored_config(void);
bool board_store_config(const void *data, uint32_t len);

/* Remember across power cuts whether the lid switches must be seen open.
 * Returns false if it could not be written. */
bool board_cover_needed(void);
bool board_store_cover_needed(bool needed);

void board_base_set(uint16_t code);   /* offset of the high-gain channel */
void board_fan(bool enable, float volts);
uint32_t board_fan_pulses(void);      /* count from the fan's speed signal */
void board_light(bool on);

/* These take between 3 and 30 us and are called from the main loop. */
float board_read_5v(void);
float board_read_temp(void);          /* processor, C */

uint32_t board_lock(void);            /* hold off interrupts, for short copies */
void board_unlock(uint32_t key);
void board_laser_kill(void);          /* LASER_EN low and LASER_SET off, at once */
#endif
