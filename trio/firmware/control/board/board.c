/* Register-level code for the STM32G474RET6 on Trio's main board.
 * Names and bits follow ST's reference manual RM0440. "ES0430" is the chip's
 * list of known faults. */
#include "board.h"
#include "air.h"
#include "pins.h"
#include "sensors.h"
#include "wires.h"
#include <math.h>
#include <string.h>

volatile uint32_t board_ticks;

#define CPU_MHZ 170u
#define VREF 3.3f
#define PWM_TOP 4095u          /* 41 kHz. The filters behind it are at 16 Hz */
/* The last 4 KB of the first 128 KB, kept free by the linker script */
#define KEEP_PAGE 62u
#define SETTINGS_PAGE 63u
#define KEEP_ADDR (FLASH_BASE + KEEP_PAGE * 2048u)
#define SETTINGS_ADDR (FLASH_BASE + SETTINGS_PAGE * 2048u)

/* ---- small helpers ---- */

uint32_t board_ms(void) { return board_ticks; }
uint32_t board_lock(void) { uint32_t p = __get_PRIMASK(); __disable_irq(); return p; }
void board_unlock(uint32_t p) { __set_PRIMASK(p); }

void delay_us(uint32_t us)
{
    uint32_t t = DWT->CYCCNT;
    while (DWT->CYCCNT - t < us * CPU_MHZ)
        ;
}

/* Wait until (reg & mask) == want, at most us microseconds */
static bool wait_for(volatile uint32_t *reg, uint32_t mask, uint32_t want, uint32_t us)
{
    uint32_t t = DWT->CYCCNT;
    while ((*reg & mask) != want)
        if (DWT->CYCCNT - t > us * CPU_MHZ)
            return false;
    return true;
}

typedef enum { IN = 0, OUT = 1, AF = 2, ANALOG = 3 } pin_mode_t;
static void pin_mode(GPIO_TypeDef *g, int pin, pin_mode_t m)
{
    g->PUPDR &= ~(3u << (2 * pin)); /* never an internal pull */
    g->MODER = (g->MODER & ~(3u << (2 * pin))) | (uint32_t)m << (2 * pin);
}
static void pin_write(GPIO_TypeDef *g, int pin, bool high)
{
    g->BSRR = high ? 1u << pin : 1u << (pin + 16);
}
static void pin_out(GPIO_TypeDef *g, int pin, bool high)
{
    pin_write(g, pin, high);
    pin_mode(g, pin, OUT);
}
static void pin_af(GPIO_TypeDef *g, int pin, uint32_t af, bool open_drain)
{
    g->AFR[pin / 8] = (g->AFR[pin / 8] & ~(15u << (4 * (pin % 8)))) | af << (4 * (pin % 8));
    if (open_drain)
        g->OTYPER |= 1u << pin;
    pin_mode(g, pin, AF);
}

/* ---- watchdog ---- */

/* Runs from its own oscillator, 250 ms. A reset makes LASER_EN float, and
 * resistors on the board pull the lasers' enable line low. */
void watchdog_start(void)
{
    IWDG->KR = 0xCCCC;
    IWDG->KR = 0x5555;
    IWDG->PR = 3; /* 32 kHz / 32 */
    IWDG->RLR = 250;
    while (IWDG->SR)
        ;
    IWDG->KR = 0xAAAA;
}

void watchdog_feed(void)
{
    /* Debuggers like to freeze the watchdog while the program is halted. Undo
     * that, or a breakpoint could leave the lasers on. */
    DBGMCU->APB1FZR1 &= ~DBGMCU_APB1FZR1_DBG_IWDG_STOP;
    IWDG->KR = 0xAAAA;
}

/* ---- clocks and pins ---- */

static void clocks(void)
{
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    PWR->CR3 |= PWR_CR3_UCPD_DBDIS; /* frees PB4 from its USB-C pull-down */
    PWR->CR5 &= ~PWR_CR5_R1MODE;    /* boost mode, needed above 150 MHz */
    FLASH->ACR = FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS)
        ;
    /* 16 MHz internal oscillator / 4 x 85 / 2 = 170 MHz */
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | 3u << RCC_PLLCFGR_PLLM_Pos |
                   85u << RCC_PLLCFGR_PLLN_Pos | RCC_PLLCFGR_PLLREN;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY))
        ;
    RCC->CFGR = RCC_CFGR_HPRE_DIV2; /* one step at half speed, as RM0440 asks */
    RCC->CFGR = RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    delay_us(2);
    RCC->CFGR = RCC_CFGR_SW_PLL;

    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM3EN | RCC_APB1ENR1_TIM4EN | RCC_APB1ENR1_TIM7EN | RCC_APB1ENR1_I2C1EN | RCC_APB1ENR1_RTCAPBEN;
    RCC->APB1ENR2 |= RCC_APB1ENR2_LPUART1EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN | RCC_AHB2ENR_ADC345EN | RCC_AHB2ENR_DAC1EN | RCC_AHB2ENR_DAC2EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    RCC->CCIPR = (RCC->CCIPR & ~(RCC_CCIPR_I2C1SEL | RCC_CCIPR_LPUART1SEL)) | RCC_CCIPR_I2C1SEL_1; /* 16 MHz, 170 MHz */
    (void)RCC->APB2ENR;
}

static void pins(void)
{
    /* All other pins stay as after reset: analog, no pull. */
    pin_out(GPIOA, PIN_PUMP_EN, false);
    pin_out(GPIOC, PIN_HV_EN, false);
    pin_mode(GPIOA, PIN_COVER_OK, IN);
    pin_mode(GPIOB, PIN_COVER_MID, IN);
    pin_mode(GPIOC, PIN_CLAMP_MON, IN);
    for (int k = 0; k < LASERS; k++)
        pin_mode(GPIOC, PIN_G_FLT + k, IN);
    pin_out(GPIOC, PIN_LED_A, false);
    pin_out(GPIOD, PIN_TRIG, false);
    pin_mode(GPIOC, PIN_FAN_TACH, IN); /* pulled up on the power board */
    pin_mode(GPIOC, PIN_BTN1, IN);
    GPIOC->PUPDR |= 1u << (2 * PIN_BTN1);
    /* Four wires that are only ever let go or pulled low */
    GPIOA->OTYPER |= 1u << PIN_PB_SDA | 1u << PIN_PB_SCL;
    pin_out(GPIOA, PIN_PB_SDA, true);
    pin_out(GPIOA, PIN_PB_SCL, true);
    GPIOF->OTYPER |= 1u << PIN_AIR_SDA | 1u << PIN_AIR_SCL;
    pin_out(GPIOF, PIN_AIR_SDA, true);
    pin_out(GPIOF, PIN_AIR_SCL, true);
    /* The counter's reset pin has its own pull-up to its own supply */
    GPIOC->OTYPER |= 1u << PIN_MP_RST;
    pin_out(GPIOC, PIN_MP_RST, true);
}

/* ---- settings of the pump and the violet sensor's supply: filtered pulses ---- */

static void pulses(void)
{
    TIM3->PSC = 0;
    TIM3->ARR = PWM_TOP - 1;
    TIM3->CCMR1 = 6u << TIM_CCMR1_OC1M_Pos | TIM_CCMR1_OC1PE | 6u << TIM_CCMR1_OC2M_Pos | TIM_CCMR1_OC2PE;
    TIM3->CCR1 = PWM_TOP; /* always high: slowest pump, lowest voltage */
    TIM3->CCR2 = PWM_TOP;
    TIM3->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
    pin_af(GPIOB, PIN_PUMP_SET, 2, false);
    pin_af(GPIOB, PIN_HV_SET, 2, false);
}

static uint32_t volts_to_code(float v)
{
    float c = v / VREF * 4095.0f;
    return c < 0 || isnan(c) ? 0 : c > 4095 ? 4095 : (uint32_t)(c + 0.5f);
}

/* A setting that isn't a number must not give the highest voltage, which is at 0 V. */
static uint32_t slowest_if_bad(float v) { return isnan(v) ? PWM_TOP : volts_to_code(v); }

void board_pump(bool enable, float set_v)
{
    TIM3->CCR1 = slowest_if_bad(set_v);
    pin_write(GPIOA, PIN_PUMP_EN, enable);
}

void board_bias(bool enable, float set_v)
{
    TIM3->CCR2 = slowest_if_bad(set_v);
    pin_write(GPIOC, PIN_HV_EN, enable);
}

/* ---- fan ---- */

#define FAN_TOP (CPU_MHZ * 1000u / 25u) /* 25 kHz */
static volatile uint32_t fan_pulses;

/* A high level slows the fan, so without this program it runs at full speed. */
void board_fan(float share)
{
    float slow = share >= 0 && share <= 1 ? 1 - share : 0;
    TIM4->CCR1 = (uint32_t)(slow * (float)FAN_TOP + 0.5f);
}

static void fan_start(void)
{
    TIM4->PSC = 0;
    TIM4->ARR = FAN_TOP - 1;
    TIM4->CCMR1 = 6u << TIM_CCMR1_OC1M_Pos | TIM_CCMR1_OC1PE;
    TIM4->CCR1 = 0;
    TIM4->CCER = TIM_CCER_CC1E;
    TIM4->EGR = TIM_EGR_UG;
    TIM4->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
    pin_af(GPIOB, PIN_FAN_PWM, 2, false);
}

/* At most one pulse in a ms: a noisy wire must not take the processor's time.
 * The ms timer switches the interrupt on again. */
void EXTI15_10_IRQHandler(void)
{
    NVIC_DisableIRQ(EXTI15_10_IRQn);
    EXTI->PR1 = 1u << PIN_FAN_TACH;
    fan_pulses++;
}

void fan_interrupt_again(void) { NVIC_EnableIRQ(EXTI15_10_IRQn); }

int board_fan_pulses(void)
{
    static uint32_t told;
    uint32_t n = fan_pulses, new = n - told;
    told = n;
    return (int)new;
}

bool board_button(void) { return !(GPIOC->IDR >> PIN_BTN1 & 1); }

/* ---- the two pairs of wires for wires.h ---- */

static bus_t bus;
void board_wires(bus_t b) { bus = b; }

static GPIO_TypeDef *wire_pin(wire_t w, int *pin)
{
    if (bus == BUS_AIR) {
        *pin = w == WIRE_CLOCK ? PIN_AIR_SCL : PIN_AIR_SDA;
        return GPIOF;
    }
    *pin = w == WIRE_CLOCK ? PIN_PB_SCL : PIN_PB_SDA;
    return GPIOA;
}

void board_wire(wire_t w, bool high)
{
    int pin;
    GPIO_TypeDef *g = wire_pin(w, &pin);
    pin_write(g, pin, high);
}

bool board_wire_high(wire_t w)
{
    int pin;
    GPIO_TypeDef *g = wire_pin(w, &pin);
    return g->IDR >> pin & 1;
}

void board_wire_wait(void) { delay_us(10); }

/* ---- converters ---- */

static void adc_on(ADC_TypeDef *a)
{
    a->CR = 0; /* leave deep power-down */
    a->CR = ADC_CR_ADVREGEN;
    delay_us(30);
    a->CR = ADC_CR_ADVREGEN | ADC_CR_ADCAL;
    while (a->CR & ADC_CR_ADCAL)
        ;
    delay_us(1);
    a->ISR = ADC_ISR_ADRDY;
    a->CR = ADC_CR_ADVREGEN | ADC_CR_ADEN;
    while (!(a->ISR & ADC_ISR_ADRDY))
        ;
    /* 247.5 clocks, 5.8 us: enough for the dividers of 25 kohm */
    a->SMPR1 = 0x36DB6DB6;
    a->SMPR2 = 0x06DB6DB6;
    a->CFGR = ADC_CFGR_JQDIS | ADC_CFGR_OVRMOD;
}

static uint32_t order(int a, int b, int c, int d)
{
    return 3u << ADC_JSQR_JL_Pos | (uint32_t)a << ADC_JSQR_JSQ1_Pos | (uint32_t)b << ADC_JSQR_JSQ2_Pos |
           (uint32_t)c << ADC_JSQR_JSQ3_Pos | (uint32_t)d << ADC_JSQR_JSQ4_Pos;
}

static void converters(void)
{
    ADC12_COMMON->CCR = ADC_CCR_CKMODE; /* 170 / 4 = 42.5 MHz */
    ADC345_COMMON->CCR = ADC_CCR_CKMODE;
    adc_on(ADC1);
    adc_on(ADC2);
    adc_on(ADC3);
    /* The first conversion after a pause of 1 ms may be wrong (ES0430 2.7.9),
     * so the first channel is converted twice and the first is ignored. */
    ADC3->JSQR = order(CH_G_TEMP, CH_G_TEMP, CH_R_TEMP, CH_G_VMON);

    /* With output buffer. It can't go below some 50 mV, so for zero the output
     * is switched off. All three start out that way. */
    DAC1->MCR = 2u << DAC_MCR_HFSEL_Pos;
    DAC2->MCR = 2u << DAC_MCR_HFSEL_Pos;
    DAC1->DHR12R1 = 0;
    DAC1->DHR12R2 = 0;
    DAC2->DHR12R1 = 0;
}

static bool powered_up;
bool board_power_up(void) { return powered_up; }

void board_init(void)
{
    /* First of all: lasers off, driven rather than floating */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN | RCC_AHB2ENR_GPIODEN |
                    RCC_AHB2ENR_GPIOFEN;
    (void)RCC->AHB2ENR;
    pin_out(GPIOA, PIN_LASER_EN, false);
    uint32_t why = RCC->CSR;
    powered_up = why & RCC_CSR_BORRSTF &&
                 !(why & (RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF | RCC_CSR_SFTRSTF | RCC_CSR_LPWRRSTF));
    RCC->CSR |= RCC_CSR_RMVF;
    clocks();
    pins();
    pulses();
    fan_start();
    board_clock_start();
    converters();
    NVIC_SetPriorityGrouping(3); /* 16 levels, no sub-levels */
}

static void convert(ADC_TypeDef *a)
{
    a->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    a->CR = ADC_CR_ADVREGEN | ADC_CR_JADSTART;
}

static bool converted(ADC_TypeDef *a) { return wait_for(&a->ISR, ADC_ISR_JEOS, ADC_ISR_JEOS, 60); }

static float volts(uint32_t code) { return (float)code * VREF / 4095.0f; }

/* Supplies: one of them each ms */
static const struct { int channel; float ratio; } slow[] = {
    {CH_V6_MON, V6_RATIO}, {CH_V9_MON, V9_RATIO}, {CH_PUMP_MON, PUMP_RATIO}, {CH_HV_MON, HV_RATIO}};
#define SLOW 4
static volatile float slow_v[SLOW] = {NAN, NAN, NAN, NAN}, input_v = NAN, pump_ratio = NAN;

/* A reading that failed is not a number, and lasers.c takes that as a fault. */
void board_read_lasers(lasers_in_t *in)
{
    static uint32_t next;
    ADC1->JSQR = order(CH_G_IMON, CH_G_IMON, CH_R_IMON, CH_V_IMON);
    ADC2->JSQR = order(CH_PWR_MON_HI, CH_PWR_MON_HI, CH_V_TEMP, CH_V_VMON);
    convert(ADC1);
    convert(ADC2);
    convert(ADC3);
    bool ok1 = converted(ADC1), ok2 = converted(ADC2), ok3 = converted(ADC3);
    in->current_ma[GREEN] = ok1 ? volts(ADC1->JDR2) * IMON_MA_PER_V : NAN;
    in->current_ma[RED] = ok1 ? volts(ADC1->JDR3) * IMON_MA_PER_V : NAN;
    in->current_ma[VIOLET] = ok1 ? volts(ADC1->JDR4) * IMON_MA_PER_V : NAN;
    in->temp_ratio[VIOLET] = ok2 ? (float)ADC2->JDR3 / 4095.0f : NAN;
    in->laser_v[VIOLET] = ok2 ? volts(ADC2->JDR4) * V_VMON_RATIO : NAN;
    in->temp_ratio[GREEN] = ok3 ? (float)ADC3->JDR2 / 4095.0f : NAN;
    in->temp_ratio[RED] = ok3 ? (float)ADC3->JDR3 / 4095.0f : NAN;
    in->laser_v[GREEN] = ok3 ? volts(ADC3->JDR4) * G_VMON_RATIO : NAN;
    float hi = ok2 ? volts(ADC2->JDR2) : NAN;

    uint32_t k = next++ % SLOW;
    ADC1->JSQR = order(CH_PWR_MON, CH_R_VMON, CH_V12_MON, slow[k].channel);
    ADC2->JSQR = order(CH_PUMP_TEMP, CH_PUMP_TEMP, CH_PUMP_TEMP, CH_PUMP_TEMP);
    convert(ADC1);
    convert(ADC2);
    ok1 = converted(ADC1);
    pump_ratio = converted(ADC2) ? (float)ADC2->JDR4 / 4095.0f : NAN;
    float lo = ok1 ? volts(ADC1->JDR1) : NAN;
    in->laser_v[RED] = ok1 ? volts(ADC1->JDR2) * R_VMON_RATIO : NAN;
    in->input_v = input_v = ok1 ? volts(ADC1->JDR3) * V12_RATIO : NAN;
    slow_v[k] = ok1 ? volts(ADC1->JDR4) * slow[k].ratio : NAN;

    in->trap_v = hi < TRAP_HI_MAX_V ? (hi - TRAP_ZERO_V) / TRAP_HI_GAIN : lo - TRAP_ZERO_V;
    in->trap_full = lo > TRAP_FULL_V;
    in->cover_ok = cover_ok();
    in->cover_mid = GPIOB->IDR >> PIN_COVER_MID & 1;
    uint32_t c = GPIOC->IDR;
    in->clamped = c >> PIN_CLAMP_MON & 1;
    for (int i = 0; i < LASERS; i++)
        in->fuse_ok[i] = c >> (PIN_G_FLT + i) & 1;
}

supplies_t board_supplies(void)
{
    return (supplies_t){.input_v = input_v, .v9 = slow_v[1], .v6 = slow_v[0], .pump_v = slow_v[2], .bias_v = slow_v[3]};
}

float board_pump_ratio(void) { return pump_ratio; }

/* ---- lasers, lights, the counter's lines ---- */

bool cover_ok(void) { return GPIOA->IDR >> PIN_COVER_OK & 1; }
void laser_enable(bool on) { pin_write(GPIOA, PIN_LASER_EN, on); }
void board_laser_kill(void) { laser_enable(false); }

void laser_set(int k, float v)
{
    DAC_TypeDef *d = k == VIOLET ? DAC2 : DAC1;
    uint32_t code = volts_to_code(v), on = k == RED ? DAC_CR_EN2 : DAC_CR_EN1;
    if (k == RED)
        d->DHR12R2 = code;
    else
        d->DHR12R1 = code;
    if (code)
        d->CR |= on;
    else
        d->CR &= ~on; /* 30 kohm on the board pull the setting to 0 V */
}

void board_yellow(bool on) { pin_write(GPIOC, PIN_LED_A, on); }

void board_leds(bool measuring, bool warn)
{
    board_yellow(warn ? (board_ticks & 512) != 0 : measuring);
}

void board_trig(bool high) { pin_write(GPIOD, PIN_TRIG, high); }
void board_counter_reset(bool hold) { pin_write(GPIOC, PIN_MP_RST, !hold); }

/* ---- timers and interrupts ---- */

void ms_timer_start(void)
{
    TIM7->PSC = CPU_MHZ - 1;
    TIM7->ARR = 999;
    TIM7->EGR = TIM_EGR_UG;
    TIM7->SR = 0;
    TIM7->DIER = TIM_DIER_UIE;
    TIM7->CR1 = TIM_CR1_CEN;
    NVIC_SetPriority(TIM7_DAC_IRQn, 1);
    NVIC_EnableIRQ(TIM7_DAC_IRQn);
}

void cover_interrupt_start(void)
{
    SYSCFG->EXTICR[2] &= ~SYSCFG_EXTICR3_EXTI9; /* line 9 from port A */
    EXTI->FTSR1 |= 1u << PIN_COVER_OK;
    EXTI->PR1 = 1u << PIN_COVER_OK;
    EXTI->IMR1 |= 1u << PIN_COVER_OK;
    NVIC_SetPriority(EXTI9_5_IRQn, 0);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
}

void fan_interrupt_start(void)
{
    SYSCFG->EXTICR[2] = (SYSCFG->EXTICR[2] & ~SYSCFG_EXTICR3_EXTI11) | SYSCFG_EXTICR3_EXTI11_PC;
    EXTI->FTSR1 |= 1u << PIN_FAN_TACH;
    EXTI->PR1 = 1u << PIN_FAN_TACH;
    EXTI->IMR1 |= 1u << PIN_FAN_TACH;
    NVIC_SetPriority(EXTI15_10_IRQn, 8);
    fan_interrupt_again();
}

/* ---- serial link to the counter, 1 Mbit/s, both ways by DMA ---- */

#define RX_SIZE 1024u
#define TX_SIZE 6144u
static uint8_t rx[RX_SIZE], tx[TX_SIZE];
static uint32_t rx_out, tx_in, tx_out, tx_going; /* tx_going: bytes the DMA has now */

void uart_start(void)
{
    LPUART1->CR1 = 0;
    LPUART1->BRR = 256u * CPU_MHZ;   /* 170 MHz x 256 / 1 MHz */
    LPUART1->CR3 = USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_OVRDIS;
    DMAMUX1_Channel2->CCR = 34;      /* LPUART1_RX */
    DMA1_Channel3->CPAR = (uint32_t)&LPUART1->RDR;
    DMA1_Channel3->CMAR = (uint32_t)rx;
    DMA1_Channel3->CNDTR = RX_SIZE;
    DMA1_Channel3->CCR = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_EN;
    DMAMUX1_Channel3->CCR = 35;      /* LPUART1_TX */
    DMA1_Channel4->CPAR = (uint32_t)&LPUART1->TDR;
    LPUART1->CR1 = USART_CR1_FIFOEN | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    pin_af(GPIOB, PIN_UART_TX, 8, false);
    pin_af(GPIOB, PIN_UART_RX, 8, false);
    /* the line floats while the counter is in reset */
    GPIOB->PUPDR |= 1u << (2 * PIN_UART_RX);
}

int uart_byte(void)
{
    if (rx_out == (RX_SIZE - DMA1_Channel3->CNDTR) % RX_SIZE)
        return -1;
    int b = rx[rx_out];
    rx_out = (rx_out + 1) % RX_SIZE;
    return b;
}

void uart_poll(void)
{
    if (tx_going) {
        if (DMA1_Channel4->CNDTR)
            return;
        tx_out = (tx_out + tx_going) % TX_SIZE;
        tx_going = 0;
    }
    if (tx_in == tx_out)
        return;
    tx_going = (tx_in > tx_out ? tx_in : TX_SIZE) - tx_out;
    DMA1_Channel4->CCR = 0;
    DMA1_Channel4->CMAR = (uint32_t)&tx[tx_out];
    DMA1_Channel4->CNDTR = tx_going;
    DMA1_Channel4->CCR = DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_EN;
}

bool board_send(const uint8_t *packet, int n)
{
    uint32_t room = (tx_out + TX_SIZE - tx_in - 1) % TX_SIZE, len = (uint32_t)n;
    if (n <= 0 || len > room)
        return false;
    uint32_t first = len < TX_SIZE - tx_in ? len : TX_SIZE - tx_in;
    memcpy(tx + tx_in, packet, first);
    memcpy(tx, packet + first, len - first);
    tx_in = (tx_in + len) % TX_SIZE;
    uart_poll();
    return true;
}

/* ---- I2C, 100 kHz, waiting in the main loop ---- */

void i2c_start(void)
{
    /* A sensor that was cut off halfway may hold SDA low. Nine clocks free it. */
    GPIOA->OTYPER |= 1u << PIN_I2C_SCL;
    pin_out(GPIOA, PIN_I2C_SCL, true);
    for (int i = 0; i < 9; i++) {
        pin_write(GPIOA, PIN_I2C_SCL, false);
        delay_us(5);
        pin_write(GPIOA, PIN_I2C_SCL, true);
        delay_us(5);
    }
    pin_af(GPIOA, PIN_I2C_SCL, 4, true);
    pin_af(GPIOB, PIN_I2C_SDA, 4, true);
    I2C1->CR1 = 0;
    I2C1->TIMINGR = 0x30420F13; /* RM0440 example: 100 kHz from 16 MHz */
    I2C1->CR1 = I2C_CR1_PE;
}

static bool i2c_transfer(uint8_t addr, const uint8_t *out, int n_out, uint8_t *in, int n_in)
{
    const uint32_t bad = I2C_ISR_NACKF | I2C_ISR_BERR | I2C_ISR_ARLO;
    uint32_t t = DWT->CYCCNT;
#define I2C_WAIT(flag) \
    while (!(I2C1->ISR & (flag))) \
        if ((I2C1->ISR & bad) || DWT->CYCCNT - t > 5000 * CPU_MHZ) \
            goto fail
    I2C1->ICR = 0x3F38;
    if (n_out) {
        I2C1->CR2 = (uint32_t)addr << 1 | (uint32_t)n_out << I2C_CR2_NBYTES_Pos | I2C_CR2_START;
        for (int i = 0; i < n_out; i++) {
            I2C_WAIT(I2C_ISR_TXIS);
            I2C1->TXDR = out[i];
        }
        I2C_WAIT(I2C_ISR_TC);
    }
    if (n_in) {
        I2C1->CR2 = (uint32_t)addr << 1 | (uint32_t)n_in << I2C_CR2_NBYTES_Pos |
                    I2C_CR2_RD_WRN | I2C_CR2_START;
        for (int i = 0; i < n_in; i++) {
            I2C_WAIT(I2C_ISR_RXNE);
            in[i] = (uint8_t)I2C1->RXDR;
        }
        I2C_WAIT(I2C_ISR_TC);
    }
    I2C1->CR2 |= I2C_CR2_STOP;
    I2C_WAIT(I2C_ISR_STOPF);
    return true;
fail:
    i2c_start(); /* start afresh */
    return false;
#undef I2C_WAIT
}

bool board_read_flow(uint8_t raw[9])
{
    static bool running;
    if (running && i2c_transfer(SDP_ADDR, NULL, 0, raw, 9))
        return true;
    /* Not measuring yet, or it was unplugged: tell it to start. The next call
     * finds a reading. */
    const uint8_t stop[] = {SDP_STOP >> 8, SDP_STOP & 0xFF};
    const uint8_t start[] = {SDP_START >> 8, SDP_START & 0xFF};
    i2c_transfer(SDP_ADDR, stop, 2, NULL, 0);
    delay_us(600);
    running = i2c_transfer(SDP_ADDR, start, 2, NULL, 0);
    return false;
}

bool board_read_nozzle(uint8_t raw[4]) { return i2c_transfer(NOZZLE_ADDR, NULL, 0, raw, 4); }

static bool bme_write(uint8_t reg, uint8_t v)
{
    const uint8_t b[] = {reg, v};
    return i2c_transfer(BME_ADDR, b, 2, NULL, 0);
}

static bool bme_read(uint8_t reg, uint8_t *to, int n)
{
    return i2c_transfer(BME_ADDR, &reg, 1, to, n);
}

bool board_read_air_cal(uint8_t a[26], uint8_t b[7])
{
    uint8_t id = 0;
    /* humidity x1; pressure, temperature x1, repeat every 0.5 s */
    return bme_read(0xD0, &id, 1) && id == 0x60 && bme_read(0x88, a, 26) &&
           bme_read(0xE1, b, 7) && bme_write(0xF2, 1) && bme_write(0xF5, 4 << 5) &&
           bme_write(0xF4, 1 << 5 | 1 << 2 | 3);
}

bool board_read_air(uint8_t raw[8]) { return bme_read(0xF7, raw, 8); }

/* ---- flash: settings, and what must survive a power cut ---- */

/* Power that fails during a write can leave 8 bytes that don't pass the
 * chip's error check. Reading them raises the NMI, which would otherwise count
 * as a crash, again at every start. */
static volatile bool flash_checking, flash_bad;

bool board_flash_error(void)
{
    if (!flash_checking || !(FLASH->ECCR & FLASH_ECCR_ECCD))
        return false;
    FLASH->ECCR = FLASH_ECCR_ECCD; /* writing 1 clears it */
    flash_bad = true;
    return true;
}

static bool page_readable(uint32_t page)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(FLASH_BASE + page * 2048u);
    flash_bad = false;
    flash_checking = true;
    __DSB();
    for (int i = 0; i < 512; i++)
        (void)p[i];
    __DSB();
    __ISB();
    flash_checking = false;
    return !flash_bad;
}

static bool flash_open(void)
{
    /* The page numbers assume two banks, as the chip is delivered. */
    if (!(FLASH->OPTR & FLASH_OPTR_DBANK))
        return false;
    watchdog_feed();
    FLASH->KEYR = 0x45670123;
    FLASH->KEYR = 0xCDEF89AB;
    FLASH->ACR &= ~FLASH_ACR_DCEN;
    FLASH->SR = FLASH->SR; /* clear old errors */
    return true;
}

static void flash_close(void)
{
    FLASH->CR = FLASH_CR_LOCK;
    FLASH->ACR |= FLASH_ACR_DCRST;
    FLASH->ACR &= ~FLASH_ACR_DCRST;
    FLASH->ACR |= FLASH_ACR_DCEN;
}

static void flash_erase(uint32_t page)
{
    FLASH->CR = FLASH_CR_PER | page << FLASH_CR_PNB_Pos;
    FLASH->CR |= FLASH_CR_STRT;
    wait_for(&FLASH->SR, FLASH_SR_BSY, 0, 100000);
    FLASH->CR = 0;
}

static void flash_write(uint32_t addr, uint32_t w0, uint32_t w1)
{
    volatile uint32_t *to = (volatile uint32_t *)addr;
    FLASH->CR = FLASH_CR_PG;
    to[0] = w0;
    __ISB();
    to[1] = w1;
    wait_for(&FLASH->SR, FLASH_SR_BSY, 0, 1000);
    FLASH->CR = 0;
}

const void *board_stored_settings(void)
{
    static const uint8_t nothing[2048];
    return page_readable(SETTINGS_PAGE) ? (const void *)SETTINGS_ADDR : nothing;
}

bool board_store_settings(const void *data, uint32_t len)
{
    if (len > 2048 || !flash_open())
        return false;
    flash_erase(SETTINGS_PAGE);
    for (uint32_t i = 0; i < len; i += 8) {
        uint32_t w[2] = {0xFFFFFFFF, 0xFFFFFFFF};
        memcpy(w, (const uint8_t *)data + i, len - i < 8 ? len - i : 8);
        flash_write(SETTINGS_ADDR + i, w[0], w[1]);
    }
    flash_close();
    return page_readable(SETTINGS_PAGE) && memcmp((const void *)SETTINGS_ADDR, data, len) == 0;
}

/* Eight bytes that can't be read come out as zeros, which keep.c takes as a
 * damaged record. The records before it, and a lock in them, still count. */
static const uint32_t (*keep_log(void))[2]
{
    static uint32_t log[KEEP_RECORDS][2];
    const volatile uint32_t(*p)[2] = (const volatile uint32_t(*)[2])KEEP_ADDR;
    flash_checking = true;
    for (int i = 0; i < KEEP_RECORDS; i++) {
        flash_bad = false;
        __DSB();
        log[i][0] = p[i][0];
        log[i][1] = p[i][1];
        __DSB();
        __ISB();
        if (flash_bad)
            log[i][0] = log[i][1] = 0;
    }
    flash_checking = false;
    return (const uint32_t(*)[2])log;
}

/* Kept by the clock's battery, like the clock */
uint32_t board_last_alive(void) { return TAMP->BKP0R; }
void board_alive(uint32_t unix_s) { TAMP->BKP0R = unix_s; }

keep_t board_kept(void) { return keep_read(keep_log()); }

bool board_keep(keep_t k)
{
    int i = keep_next(keep_log());
    uint32_t w[2];
    keep_record(k, w);
    if (!flash_open())
        return false;
    if (i == KEEP_RECORDS) {
        flash_erase(KEEP_PAGE);
        i = 0;
    }
    flash_write(KEEP_ADDR + 8u * (uint32_t)i, w[0], w[1]);
    flash_close();
    const uint32_t(*log)[2] = keep_log();
    return log[i][0] == w[0] && log[i][1] == w[1];
}
