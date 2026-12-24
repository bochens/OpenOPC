/* Pins of the STM32G474RET6 on Trio's main board (trio/electronics/main-board).
 * A new board revision should need changes here only.
 *
 * PA0  G_IMON     ADC1_IN1       PB0  G_TEMP     ADC3_IN12
 * PA1  R_IMON     ADC1_IN2       PB1  R_TEMP     ADC3_IN1
 * PA2  V_IMON     ADC1_IN3       PB2  V_TEMP     ADC2_IN12
 * PA3  PWR_MON    ADC1_IN4       PB4  PUMP_SET   TIM3_CH1, AF2
 * PA4  G_SET      DAC1_OUT1      PB5  HV_SET     TIM3_CH2, AF2
 * PA5  R_SET      DAC1_OUT2      PB7  I2C_SDA    I2C1, AF4
 * PA6  V_SET      DAC2_OUT1      PB9  COVER_MID  input, never an output
 * PA7  PWR_MON_HI ADC2_IN4       PB10 UART_MP    LPUART1_RX, AF8, from the counter
 * PA8  LASER_EN                  PB11 UART_PM    LPUART1_TX, AF8, to the counter
 * PA9  COVER_OK   input, never   PB12 HV_MON     ADC1_IN11
 *                 an output      PB13 G_VMON     ADC3_IN5
 * PA10 PUMP_EN                   PB14 R_VMON     ADC1_IN5
 * PA11 PB_SDA     charger, moved step by step    PB6 FAN_PWM TIM4_CH1, AF2. High slows the fan
 * PA12 PB_SCL     the same       PF0 AIR_SDA, PF1 AIR_SCL: sensor outside the box, the same
 * PA15 I2C_SCL    I2C1, AF4      PB15 V_VMON     ADC2_IN15
 *
 * PC0  V6_MON     ADC1_IN6       PC7  G_FLT      input, low: fault
 * PC1  V9_MON     ADC1_IN7       PC8  R_FLT      input
 * PC2  PUMP_MON   ADC1_IN8       PC9  V_FLT      input
 * PC3  V12_MON    ADC1_IN9       PC10 LED_A      yellow, and the lamps outside
 * PC4  CLAMP_MON  input          PC11 FAN_TACH   input, two pulses for each turn
 * PC5  PUMP_TEMP  ADC2_IN11      PC13 BTN1       input with pull-up, low: pressed
 * PC6  HV_EN                     PC12 MP_RST     open drain, never high
 * PC14, PC15      crystal of the clock, 32768 Hz. VBAT: its battery
 * PD2  TRIG       to the counter
 */
#ifndef PINS_H
#define PINS_H
#define PIN_LASER_EN 8   /* port A */
#define PIN_COVER_OK 9   /* port A */
#define PIN_PUMP_EN 10   /* port A */
#define PIN_I2C_SCL 15   /* port A */
#define PIN_PB_SDA 11    /* port A */
#define PIN_PB_SCL 12    /* port A */
#define PIN_PUMP_SET 4   /* port B */
#define PIN_HV_SET 5     /* port B */
#define PIN_FAN_PWM 6    /* port B */
#define PIN_I2C_SDA 7    /* port B */
#define PIN_COVER_MID 9  /* port B */
#define PIN_UART_RX 10   /* port B */
#define PIN_UART_TX 11   /* port B */
#define PIN_CLAMP_MON 4  /* port C */
#define PIN_HV_EN 6      /* port C */
#define PIN_G_FLT 7      /* port C, then R_FLT and V_FLT */
#define PIN_LED_A 10     /* port C */
#define PIN_FAN_TACH 11  /* port C */
#define PIN_MP_RST 12    /* port C */
#define PIN_BTN1 13      /* port C */
#define PIN_TRIG 2       /* port D */
#define PIN_AIR_SDA 0    /* port F */
#define PIN_AIR_SCL 1    /* port F */

/* ADC1 */
#define CH_G_IMON 1
#define CH_R_IMON 2
#define CH_V_IMON 3
#define CH_PWR_MON 4
#define CH_R_VMON 5
#define CH_V6_MON 6
#define CH_V9_MON 7
#define CH_PUMP_MON 8
#define CH_V12_MON 9
#define CH_HV_MON 11
/* ADC2 */
#define CH_PWR_MON_HI 4
#define CH_PUMP_TEMP 11
#define CH_V_TEMP 12
#define CH_V_VMON 15
/* ADC3 */
#define CH_R_TEMP 1
#define CH_G_VMON 5
#define CH_G_TEMP 12

/* U73, U83, U93: 200 uA/V across 1 ohm, into 47 kohm */
#define IMON_MA_PER_V (1000.0f / (200e-6f * 47e3f))
#define G_VMON_RATIO (133.0f / 33.0f)
#define R_VMON_RATIO (147.0f / 47.0f)
#define V_VMON_RATIO (133.0f / 33.0f)
#define V12_RATIO (120.0f / 20.0f)
#define V9_RATIO (133.0f / 33.0f)
#define V6_RATIO (147.0f / 47.0f)
#define PUMP_RATIO (133.0f / 33.0f)
#define HV_RATIO ((10.0f + 9980.0f + 133.0f) / 133.0f)
#define TRAP_ZERO_V (3.3f * 1.5f / 101.5f) /* R59, R60 */
#define TRAP_HI_GAIN (1.0f + 13.3f)        /* R61, R62 */
#define TRAP_HI_MAX_V 3.0f                 /* above this, take the other range */
#define TRAP_FULL_V 3.1f
#endif
