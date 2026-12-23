/* Pins of Nano's board (nano/electronics/mcu.kicad_sch), STM32G431CBU6.
 * A new board revision should need changes here only.
 *
 * PA0  SIG_HI       ADC1_IN1     PB0  LASER_IMON   ADC1_IN15
 * PA1  SIG_LO       ADC2_IN2     PB1  FAN_EN
 * PA2  LASV_MON     ADC1_IN3     PB9  COVER_MID    input, never an output
 * PA3  PWR_MON      ADC1_IN4     PB13 LASER_EN
 * PA4  BASE_SET     DAC1_OUT1    PB15 COVER_MID2   input, never an output
 * PA5  LASER_SET    DAC1_OUT2    PC13 FAN_FG
 * PA6  FAN_SET      TIM3_CH1, a fast on and off signal, smoothed by R9 and C10
 * PA7  V5_MON       ADC2_IN4
 * PA8  COVER_OK     input, never an output
 * PA9  UART_RX      USART1, with the chip's two serial pins swapped
 * PA10 UART_TX
 * PA11, PA12 USB    PA15 LED_A
 */
#ifndef PINS_H
#define PINS_H
#define PIN_FAN_SET 6     /* port A */
#define PIN_COVER_OK 8    /* port A */
#define PIN_UART_RX 9     /* port A */
#define PIN_UART_TX 10    /* port A */
#define PIN_LED_A 15      /* port A */
#define PIN_FAN_EN 1      /* port B */
#define PIN_COVER_MID 9   /* port B */
#define PIN_LASER_EN 13   /* port B */
#define PIN_COVER_MID2 15 /* port B */
#define PIN_FAN_FG 13     /* port C */

#define CH_SIG_HI 1       /* ADC1 */
#define CH_LASV_MON 3     /* ADC1 */
#define CH_PWR_MON 4      /* ADC1 */
#define CH_LASER_IMON 15  /* ADC1 */
#define CH_TEMP 16        /* ADC1, inside the chip */
#define CH_SIG_LO 2       /* ADC2 */
#define CH_V5_MON 4       /* ADC2 */

#define IMON_MA_PER_V (1000.0f / (20.0f * 3.3f)) /* U10: gain 20 across R40, 3.3 ohm */
#define HALVED 2.0f       /* R50 and R51, R3 and R4 */

/* Fan supply U4 holds R7 at 0.55 V: R6 = 28k, R7 = 4.42k, R8 + R9 = 35.5k */
#define FAN_V_AT_0 (0.55f * (1 + 28.0f / 4.42f + 28.0f / 35.5f)) /* 4.47 V */
#define FAN_V_PER_V (28.0f / 35.5f)
#endif
