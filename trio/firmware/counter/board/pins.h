/* Pins of the counting processor (U31, STM32N657X0H3Q) on Trio's main board
 * r4. The names are those of the circuit diagram. */
#ifndef TRIO_COUNTER_PINS_H
#define TRIO_COUNTER_PINS_H
#include "board.h"

/* The three converters ADS9224R, two channels each */
#define ADC_CONVST GPIOA, 2    /* TIM2 channel 3 */
#define ADC_CS GPIOA, 1        /* TIM2 channel 2. Comes back to every SPI's NSS pin */
#define ADC_SCLK GPIOA, 8      /* TIM1 channel 1 */
#define ADC_SDI GPIOG, 13
#define ADC_RST GPIOG, 1       /* low: the converters sleep */
#define TRIG GPIOB, 11         /* from the control processor. High: this moment counts */

/* The control processor, USART3 */
#define LINK_TX GPIOD, 8
#define LINK_RX GPIOD, 9

/* The memory card, SDMMC2 */
#define SD_D0 GPIOC, 4
#define SD_D1 GPIOC, 5
#define SD_D2 GPIOC, 0
#define SD_D3 GPIOE, 4
#define SD_CMD GPIOC, 3
#define SD_CLK GPIOC, 2

/* The screen board, USART10 as a clocked line */
#define SCREEN_5V GPIOD, 13
#define SCREEN_SCK GPIOB, 14
#define SCREEN_MOSI GPIOD, 15
#define SCREEN_CS GPIOD, 10    /* high: selected */
#define SCREEN_DISP GPIOD, 1   /* high: the picture shows */
#define SCREEN_LIGHT GPIOB, 6
#define BUTTON_1 GPIOE, 1      /* low: pressed */
#define BUTTON_2 GPIOD, 4
#define BUTTON_3 GPIOB, 15

/* The radio, UART7 */
#define RF_TX GPIOE, 8
#define RF_RX GPIOE, 7
#define RF_ON GPIOE, 5         /* high: the radio has power */
#define RF_BOOT GPIOE, 15      /* low when it starts: it waits for a new program */

/* The flash chip with the program, port 2 of XSPI2 */
#define PROGRAM_CS GPION, 1
#define PROGRAM_IO0 GPION, 2   /* to the chip */
#define PROGRAM_IO1 GPION, 3   /* from the chip */
#define PROGRAM_IO2 GPION, 4   /* high: may be written */
#define PROGRAM_IO3 GPION, 5   /* high: not on hold */
#define PROGRAM_CLK GPION, 6

#define LED_C GPIOE, 0
#define LED_D GPIOG, 10
#endif
