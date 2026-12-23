/* Pins of Micro's main board, STM32G474CET6. A new board revision should need
 * changes here only.
 *
 * PA0  SIG_HI       ADC1_IN1     PB0  LASER_IMON   ADC3_IN12
 * PA1  SIG_LO       ADC2_IN2     PB1  LASER_TEMP   ADC3_IN1
 * PA2  JP1_SENSE    ADC1_IN3     PB3  SD_CLK       SPI1, AF5
 * PA3  PWR_MON      ADC1_IN4     PB4  SD_OUT       SPI1, from the card
 * PA4  LED_A                     PB5  SD_IN        SPI1, to the card
 * PA5  LASER_SET    DAC1_OUT2    PB6  LOOP_OK      input, never an output
 * PA6  AIR_TEMP     ADC2_IN3
 * PA7  V5_MON       ADC2_IN4     PB7  I2C_SDA      I2C1, AF4
 * PA8  LASER_EN                  PB9  COVER_MID    input, never an output
 * PA9  COVER_OK     input, never an output
 * PA10 FAN_EN                    PB10 UART_TX      USART3, AF7
 * PA11, PA12 USB                 PB11 UART_RX      USART3, AF7
 * PA15 I2C_SCL      I2C1, AF4    PB12 SD_CS
 *                                PB14 SIG_BIG      ADC4_IN4
 * PC14, PC15 crystal of the clock, 32768 Hz. VBAT: its battery
 *
 * LASER_EN goes out to the host and back (the loop, pins 7 and 8 of the plug),
 * then through the trap, front and rear switches. LOOP_OK reads the line after
 * the loop, COVER_MID before the rear switch, COVER_OK at the end.
 */
#ifndef PINS_H
#define PINS_H
#define PIN_LED_A 4      /* port A */
#define PIN_LASER_EN 8   /* port A */
#define PIN_COVER_OK 9   /* port A */
#define PIN_FAN_EN 10    /* port A */
#define PIN_I2C_SCL 15   /* port A */
#define PIN_SD_CLK 3     /* port B */
#define PIN_SD_OUT 4     /* port B */
#define PIN_SD_IN 5      /* port B */
#define PIN_LOOP_OK 6    /* port B */
#define PIN_I2C_SDA 7    /* port B */
#define PIN_COVER_MID 9  /* port B */
#define PIN_UART_TX 10   /* port B */
#define PIN_UART_RX 11   /* port B */
#define PIN_SD_CS 12     /* port B */

#define CH_SIG_HI 1      /* ADC1 */
#define CH_JP1_SENSE 3   /* ADC1 */
#define CH_PWR_MON 4     /* ADC1 */
#define CH_SIG_LO 2      /* ADC2 */
#define CH_AIR_TEMP 3    /* ADC2 */
#define CH_V5_MON 4      /* ADC2 */
#define CH_LASER_IMON 12 /* ADC3 */
#define CH_LASER_TEMP 1  /* ADC3 */
#define CH_SIG_BIG 4     /* ADC4 */

#define IMON_MA_PER_V (1000.0f / (20.0f * 4.3f)) /* U8: gain 20 across R30, 4.3 ohm */
#endif
