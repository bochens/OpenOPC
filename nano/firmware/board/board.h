/* Low-level access to Nano's board. The rest of board_api.h is in board.c and
 * serial.c too; this adds what only the main programs use. */
#ifndef BOARD_H
#define BOARD_H
#include "board_api.h"
#include "laser.h"
#include "stm32g4xx.h"

#define BLOCK CAPTURE_BLOCK

extern uint16_t dma_hi[2 * BLOCK], dma_lo[2 * BLOCK];
extern volatile uint32_t board_ticks; /* advanced by the 1 ms interrupt */

void watchdog_start(void);
void watchdog_feed(void);
/* Everything off and safe, clocks and converters running. Interrupts that
 * were not asked for stay disabled. */
void board_init(void);
void delay_us(uint32_t us);
/* For the NMI: true if it only came from checking a damaged flash page. */
bool board_flash_error(void);

void sampling_start(void);   /* 1 MS/s into dma_hi and dma_lo, forever */
void ms_timer_start(void);   /* TIM7 interrupt every ms */
void pin_interrupts_start(void); /* COVER_OK falling, and the fan's pulses */
void fan_pulse_interrupt(void);

/* Pins and slow readings for laser_tick, about 5 us. want_lid: also look at
 * the two lid switches one by one, about 150 us. LASER_EN must be let go. */
void board_read_laser(laser_in_t *in, bool want_lid);
void laser_line(laser_line_t line);
void laser_set(bool connected, float volts);

void serial_start(void);
void serial_poll(void);
/* A finished command line and its port, or NULL. Valid until the next call. */
char *serial_line(int *port);
#endif
