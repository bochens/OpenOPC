/* Low-level access to the control processor's part of Trio's main board. The
 * rest of board_api.h and control_board.h is in board.c too; this adds what only the main programs use. */
#ifndef BOARD_H
#define BOARD_H
#include "control_board.h"
#include "lasers.h"
#include "stm32g4xx.h"

extern volatile uint32_t board_ticks; /* advanced by the 1 ms interrupt */

void watchdog_start(void);
void watchdog_feed(void);
/* Everything off and safe, clocks and converters running. Interrupts that
 * were not asked for stay disabled. */
void board_init(void);
void board_clock_start(void); /* firmware/board/rtc.c */
void delay_us(uint32_t us);
/* For the NMI: true if it only came from checking a damaged flash page. */
bool board_flash_error(void);

void ms_timer_start(void);    /* TIM7 interrupt every ms */
void cover_interrupt_start(void);
void fan_interrupt_start(void);
void fan_interrupt_again(void); /* from the ms timer: it takes one pulse at a time */

/* All pins and converters that belong to the lasers, about 50 us. Also takes
 * one of the slow supply readings. Not samples_alive and stray. */
void board_read_lasers(lasers_in_t *in);
bool cover_ok(void);
void laser_enable(bool on);
void laser_set(int laser, float volts); /* 0: output off, a resistor pulls the setting to 0 V */
void board_yellow(bool on);

void i2c_start(void);
void uart_start(void);
void uart_poll(void);
/* The next byte from the counter, or -1 */
int uart_byte(void);
#endif
