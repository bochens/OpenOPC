/* Pins of main board r4 (electronics/main-board/mcu.kicad_sch).
 * A new board revision should need changes here only.
 *
 * PA0  SIG_HI       ADC1_IN1     PB0  LASER_IMON   ADC3_IN12
 * PA1  SIG_LO       ADC2_IN2     PB1  LASER_TEMP   ADC3_IN1
 * PA2  JP1_SENSE    ADC1_IN3     PB2  AUX_IN       ADC2_IN12
 * PA3  PWR_MON      ADC1_IN4     PB4  LED_A        yellow
 * PA4  BASE_SET     DAC1_OUT1    PB5  LED_B        blue
 * PA5  LASER_SET    DAC1_OUT2    PB6  TRIG_OUT
 * PA6  PUMP_SET     DAC2_OUT1    PB7  I2C_SDA      I2C1, AF4
 * PA7  V5_MON       ADC2_IN4     PB9  COVER_MID    input, never an output
 * PA8  LASER_EN
 * PA9  COVER_OK     input, never an output
 * PA10 PUMP_EN
 * PA11, PA12 USB    PA15 I2C_SCL I2C1, AF4
 */
#ifndef PINS_H
#define PINS_H
#define PIN_LASER_EN 8   /* port A */
#define PIN_COVER_OK 9   /* port A */
#define PIN_PUMP_EN 10   /* port A */
#define PIN_I2C_SCL 15   /* port A */
#define PIN_I2C_SDA 7    /* port B */
#define PIN_LED_A 4      /* port B */
#define PIN_LED_B 5      /* port B */
#define PIN_TRIG_OUT 6   /* port B */
#define PIN_COVER_MID 9  /* port B */

#define CH_SIG_HI 1      /* ADC1 */
#define CH_JP1_SENSE 3   /* ADC1 */
#define CH_PWR_MON 4     /* ADC1 */
#define CH_SIG_LO 2      /* ADC2 */
#define CH_V5_MON 4      /* ADC2 */
#define CH_LASER_IMON 12 /* ADC3 */
#define CH_LASER_TEMP 1  /* ADC3 */

#define IMON_MA_PER_V 50.0f /* U8: gain 20 across R30, 1 ohm */
#endif
