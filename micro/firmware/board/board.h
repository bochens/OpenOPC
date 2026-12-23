/* Low-level access to Micro's main board. The rest of board_api.h is in board.c and
 * serial.c too; this adds what only the main programs use. */
#ifndef BOARD_H
#define BOARD_H
#include "board_api.h"
#include "capture.h"
#include "laser.h"
#include "stm32g4xx.h"

#define BLOCK CAPTURE_BLOCK

extern uint16_t dma_hi[2 * BLOCK], dma_lo[2 * BLOCK], dma_big[2 * BLOCK];
extern volatile uint32_t board_ticks; /* advanced by the 1 ms interrupt */

void watchdog_start(void);
void watchdog_feed(void);
/* Everything off and safe, clocks and converters running. Interrupts that
 * were not asked for stay disabled. */
void board_init(void);
void delay_us(uint32_t us);
/* For the NMI: true if it only came from checking a damaged flash page. */
bool board_flash_error(void);

void sampling_start(void);   /* 1 MS/s into dma_hi, dma_lo and dma_big, forever */
void ms_timer_start(void);   /* TIM7 interrupt every ms */
void cover_interrupt_start(void);  /* COVER_OK falling */
void i2c_start(void);
void board_clock_start(void); /* Light's rtc.c. Once, with the clocks of PWR and RTCAPB on */
/* From the COVER_OK interrupt, with LASER_EN still high: did the host's loop
 * open, and not one of the switches? Takes 50 us at most. */
bool board_loop_fell(void);

/* Pins and slow readings for laser_tick, about 12 us */
void board_read_laser(laser_in_t *in);
void laser_enable(bool on);
void laser_set(bool connected, float volts);

void serial_start(void);
void serial_poll(void);
/* A finished command line and its port, or NULL. Valid until the next call. */
char *serial_line(int *port);
#endif
