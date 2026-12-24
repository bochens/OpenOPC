/* The board code's own functions. The program's side is counter_board.h. */
#ifndef TRIO_COUNTER_BOARD_CODE_H
#define TRIO_COUNTER_BOARD_CODE_H
#include "stm32n6xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

/* Clocks, set in clocks.c from the crystal of 24 MHz */
#define TIMER_HZ 240000000u    /* the timers, and the buses between the memories */
#define BUS_HZ 120000000u      /* all other parts */

/* Lower numbers interrupt higher ones. Reading the serial lines takes a
 * moment but can't wait; finding particles takes long but can. */
enum { URGENT_TICK = 1, URGENT_LINES = 2, URGENT_SAMPLES = 5, URGENT_USB = 8 };

/* Pins (board.c) */
enum { PIN_IN = 0, PIN_OUT = 1, PIN_PART = 2 };       /* PART: driven by a part of the chip, "alternate function" */
enum { PULL_NONE = 0, PULL_UP = 1, PULL_DOWN = 2 };
void pin_mode(GPIO_TypeDef *port, unsigned pin, unsigned mode, unsigned function, unsigned pull);
static inline void pin_set(GPIO_TypeDef *port, unsigned pin, bool high)
{
    port->BSRR = high ? 1u << pin : 1u << (pin + 16);
}
static inline bool pin_get(GPIO_TypeDef *port, unsigned pin) { return port->IDR >> pin & 1; }
void delay_ns(uint32_t ns);

void board_start(void);
void watchdog_start(void);
void watchdog_feed(void);

/* A DMA channel that may use the memory of the protected world, in which this
 * program runs */
void dma_open(DMA_Channel_TypeDef *ch, unsigned index);
void dma_stop(DMA_Channel_TypeDef *ch);

void clocks_start(void);

void lines_start(void);        /* the serial lines to the control processor and the radio */
void lines_poll(void);         /* hands over what came in */
bool lines_joined(void);       /* USB belongs to the radio's loader now */
void lines_join(void);

/* The converters. False: they don't give the right answer to the test. */
bool converters_start(void);
void converters_stop(void);
bool converters_fault(void);   /* samples were lost since the start */

void usb_start(void);
void usb_poll(void);
int usb_read(uint8_t *to, int most);
int usb_write(const uint8_t *d, int n);
#endif
