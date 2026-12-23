/* Low-level access to main board r6 and r7. The rest of board_api.h is in board.c
 * too; this adds what only the main programs use. */
#ifndef BOARD_H
#define BOARD_H
#include "board_api.h"
#include "stm32g4xx.h"

#define BLOCK 1024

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
void cover_interrupt_start(void);

typedef struct { float current_ma, temp_ratio, monitor_v; } slow_t;
slow_t board_read_slow(void); /* about 10 us */
bool cover_ok(void);
bool cover_mid(void);
void laser_enable(bool on);
void laser_set(bool connected, float volts);
void i2c_start(void);
void board_clock_start(void); /* rtc.c. Once, with the clocks of PWR and RTCAPB on */

void usb_start(void);
void usb_poll(void);
/* A finished command line, or NULL. Valid until the next call. */
char *usb_line(void);
#endif
