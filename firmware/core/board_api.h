/* What the portable code needs from the board. Implemented by board/ for the
 * real thing and by tests/sim_board.c for the simulated instrument. */
#ifndef OPC_BOARD_API_H
#define OPC_BOARD_API_H
#include "clock.h"
#include <stdbool.h>
#include <stdint.h>

uint32_t board_ms(void);
uint32_t board_lock(void);              /* keep interrupts out */
void board_unlock(uint32_t key);

void board_laser_kill(void);            /* LASER_EN low, now */
void board_base_set(uint16_t code);     /* 12-bit BASE_SET */
void board_pump(bool enable, float set_v);
void board_leds(bool measuring, bool fault);

/* These pins share converters with the detector channels. They are read in
 * the gaps between detector samples, which takes about 10 us. */
float board_read_jp1_v(void);
float board_read_5v(void);

bool board_read_flow(uint8_t raw[9]);   /* SDP810 */
bool board_read_air_cal(uint8_t a[26], uint8_t b[7]); /* BME280, also sets it up */
bool board_read_air(uint8_t raw[8]);

/* Queue a whole text for USB. Returns false, and sends nothing, if there is
 * no room now or nobody is listening. */
bool board_write(const char *text, int len);
/* Room in the queue in bytes, or -1 if nobody is listening. */
int board_write_room(void);

/* Whether the cover must be seen open before the laser may start, kept apart
 * from the settings (cover_log.h). Storing is only for when the laser is off:
 * it can hold up the processor for some 25 ms. */
bool board_cover_needed(void);
bool board_store_cover_needed(bool needed);

/* False if this start was a restart, for example by the watchdog. */
bool board_power_up(void);

/* The battery-backed clock. Reading fails if it was never set, lost its
 * battery or has no crystal; writing fails without a crystal. */
bool board_clock_read(date_t *d);
bool board_clock_write(const date_t *d);

const void *board_stored_config(void);
bool board_store_config(const void *data, uint32_t len);
#endif
