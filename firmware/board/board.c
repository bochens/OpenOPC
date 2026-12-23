/* Register-level code for the STM32G474CE on main board r6 and r7.
 * Names and bits follow ST's reference manual RM0440. "ES0430" is the chip's
 * list of known faults. */
#include "board.h"
#include "cover_log.h"
#include "pins.h"
#include "sdcard.h"
#include "sensors.h"
#include <math.h>
#include <string.h>

uint16_t dma_hi[2 * BLOCK], dma_lo[2 * BLOCK];
volatile uint32_t board_ticks;

#define CPU_MHZ 170u
#define VREF 3.3f
/* The last 4 KB of the first 128 KB, kept free by the linker script */
#define COVER_PAGE 62u
#define CONFIG_PAGE 63u
#define COVER_ADDR (FLASH_BASE + COVER_PAGE * 2048u)
#define CONFIG_ADDR (FLASH_BASE + CONFIG_PAGE * 2048u)

static bool powered_up;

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
static void pin_af(GPIO_TypeDef *g, int pin, uint32_t af, bool open_drain)
{
    g->AFR[pin / 8] = (g->AFR[pin / 8] & ~(15u << (4 * (pin % 8)))) | af << (4 * (pin % 8));
    if (open_drain)
        g->OTYPER |= 1u << pin;
    pin_mode(g, pin, AF);
}

/* ---- watchdog ---- */

/* Runs from its own oscillator, 250 ms. A reset makes LASER_EN float, and R18
 * and R47 on the board pull the laser's enable line low. */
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
     * that, or a breakpoint could leave the laser on. */
    DBGMCU->APB1FZR1 &= ~DBGMCU_APB1FZR1_DBG_IWDG_STOP;
    IWDG->KR = 0xAAAA;
}

/* ---- clocks and pins ---- */

static void clocks(void)
{
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    PWR->CR3 |= PWR_CR3_UCPD_DBDIS; /* frees PB4 and PB6 from USB-C pull-downs */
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
    /* Half speed for SPI2, so that it can go below 400 kHz. The timers run at
     * twice that, so still at 170 MHz. */
    RCC->CFGR = RCC_CFGR_SW_PLL | RCC_CFGR_PPRE1_DIV2;

    /* 48 MHz for USB, trimmed by the computer's 1 ms ticks */
    RCC->CRRCR |= RCC_CRRCR_HSI48ON;
    while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY))
        ;
    RCC->APB1ENR1 |= RCC_APB1ENR1_CRSEN | RCC_APB1ENR1_TIM6EN | RCC_APB1ENR1_TIM7EN |
                     RCC_APB1ENR1_I2C1EN | RCC_APB1ENR1_USBEN |
                     RCC_APB1ENR1_SPI2EN | RCC_APB1ENR1_RTCAPBEN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN | RCC_AHB2ENR_ADC345EN | RCC_AHB2ENR_DAC1EN |
                    RCC_AHB2ENR_DAC2EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_I2C1SEL) | RCC_CCIPR_I2C1SEL_1; /* 16 MHz */
    (void)RCC->APB2ENR;
    CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN; /* listens to USB after reset */
}

static void pins(void)
{
    /* All other pins stay as after reset: analog, no pull. */
    pin_write(GPIOA, PIN_PUMP_EN, false);
    pin_mode(GPIOA, PIN_PUMP_EN, OUT);
    pin_mode(GPIOA, PIN_COVER_OK, IN);
    pin_mode(GPIOB, PIN_COVER_MID, IN);
    pin_write(GPIOB, PIN_LED_A, false);
    pin_write(GPIOB, PIN_LED_B, false);
    pin_write(GPIOB, PIN_TRIG_OUT, false);
    pin_mode(GPIOB, PIN_LED_A, OUT);
    pin_mode(GPIOB, PIN_LED_B, OUT);
    pin_mode(GPIOB, PIN_TRIG_OUT, OUT);
    pin_write(GPIOB, PIN_SD_CS, true);
    pin_mode(GPIOB, PIN_SD_CS, OUT);
    /* a device on the header J3 shares the card's lines: keep it silent */
    pin_write(GPIOC, PIN_EXT_CS, true);
    pin_mode(GPIOC, PIN_EXT_CS, OUT);
    pin_af(GPIOB, PIN_SD_CLK, 5, false);
    pin_af(GPIOB, PIN_SD_OUT, 5, false);
    pin_af(GPIOB, PIN_SD_IN, 5, false);
}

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
}

static uint32_t sample_time(int channel, uint32_t code) /* for channels below 10 */
{
    return code << (3 * channel);
}

static void converters(void)
{
    /* 170 / 4 = 42.5 MHz: 0.29 us per conversion plus sampling */
    ADC12_COMMON->CCR = ADC_CCR_CKMODE;
    ADC345_COMMON->CCR = ADC_CCR_CKMODE;
    adc_on(ADC1);
    adc_on(ADC2);
    adc_on(ADC3);
    /* Current, temperature: 92.5 clocks of sampling. The first conversion
     * after a pause of 1 ms may be wrong (ES0430 2.7.9), so current is
     * converted twice and the first is ignored. */
    ADC3->SMPR1 = sample_time(CH_LASER_TEMP, 5);
    ADC3->SMPR2 = 5u << (3 * (CH_LASER_IMON - 10));
    ADC3->CFGR = ADC_CFGR_JQDIS | ADC_CFGR_OVRMOD;
    ADC3->JSQR = 2u << ADC_JSQR_JL_Pos | (uint32_t)CH_LASER_IMON << ADC_JSQR_JSQ1_Pos |
                 (uint32_t)CH_LASER_IMON << ADC_JSQR_JSQ2_Pos |
                 (uint32_t)CH_LASER_TEMP << ADC_JSQR_JSQ3_Pos;

    /* All with output buffer. It can't go below 0.2 V, which none needs. */
    DAC1->MCR = 2u << DAC_MCR_HFSEL_Pos;
    DAC2->MCR = 2u << DAC_MCR_HFSEL_Pos;
    DAC1->DHR12R1 = 0;
    DAC1->DHR12R2 = 0;
    DAC2->DHR12R1 = 4095; /* slowest pump */
    DAC1->CR = DAC_CR_EN1; /* LASER_SET stays disconnected */
    DAC2->CR = DAC_CR_EN1;
    delay_us(10);
}

/* ---- battery-backed clock ---- */

/* The clock and its crystal keep running on the battery while the power is
 * off. So this starts them only if they stand still. The crystal can take 2 s
 * to start; nothing waits for it. Without one, reading and setting fail. */
static void clock_start(void)
{
    PWR->CR4 &= ~PWR_CR4_VBE; /* never charge the battery: a CR1220 may burst */
    PWR->CR1 |= PWR_CR1_DBP;  /* allow changes to the clock */
    (void)PWR->CR1;
    uint32_t source = RCC->BDCR & RCC_BDCR_RTCSEL;
    if (source && source != RCC_BDCR_RTCSEL_0) { /* another program's choice */
        RCC->BDCR = RCC_BDCR_BDRST;
        RCC->BDCR = 0;
    }
    if (!(RCC->BDCR & RCC_BDCR_LSEON)) {
        /* medium high drive, for a crystal of 7 pF and up to 70 kohm */
        RCC->BDCR = (RCC->BDCR & ~RCC_BDCR_LSEDRV) | RCC_BDCR_LSEDRV_1;
        RCC->BDCR |= RCC_BDCR_LSEON;
    }
}

static uint32_t to_bcd(int v) { return (uint32_t)(v / 10 << 4 | v % 10); }
static int from_bcd(uint32_t v) { return (int)((v >> 4 & 15) * 10 + (v & 15)); }

bool board_clock_read(date_t *d)
{
    uint32_t time, date, again;
    if (!(RCC->BDCR & RCC_BDCR_LSERDY) || !(RCC->BDCR & RCC_BDCR_RTCEN) ||
        !(RTC->ICSR & RTC_ICSR_INITS)) /* set once the year is not 0 */
        return false;
    int tries = 5;
    do { /* until it didn't step on in between */
        time = RTC->TR;
        date = RTC->DR;
        again = RTC->TR;
    } while (time != again && --tries);
    d->year = 2000 + from_bcd(date >> 16 & 0xFF);
    d->month = from_bcd(date >> 8 & 0x1F);
    d->day = from_bcd(date & 0x3F);
    d->hour = from_bcd(time >> 16 & 0x3F);
    d->minute = from_bcd(time >> 8 & 0x7F);
    d->second = from_bcd(time & 0x7F);
    return tries > 0;
}

bool board_clock_write(const date_t *d)
{
    if (!(RCC->BDCR & RCC_BDCR_LSERDY))
        return false;
    RCC->BDCR |= RCC_BDCR_RTCSEL_0 | RCC_BDCR_RTCEN;
    RTC->WPR = 0xCA; /* unlock */
    RTC->WPR = 0x53;
    RTC->ICSR |= RTC_ICSR_INIT;
    bool ok = wait_for(&RTC->ICSR, RTC_ICSR_INITF, RTC_ICSR_INITF, 1000);
    if (ok) {
        RTC->PRER = 255; /* 32768 Hz / 128 / 256, in two writes as RM0440 asks */
        RTC->PRER = 127u << RTC_PRER_PREDIV_A_Pos | 255;
        RTC->TR = to_bcd(d->hour) << 16 | to_bcd(d->minute) << 8 | to_bcd(d->second);
        RTC->DR = to_bcd(d->year - 2000) << 16 | (uint32_t)date_weekday(d) << RTC_DR_WDU_Pos |
                  to_bcd(d->month) << 8 | to_bcd(d->day);
        RTC->CR = RTC_CR_BYPSHAD; /* 24 hours; read the counters themselves */
    }
    RTC->ICSR &= ~RTC_ICSR_INIT;
    RTC->WPR = 0xFF;
    return ok;
}

static uint32_t volts_to_code(float v)
{
    float c = v / VREF * 4095.0f;
    return c < 0 || isnan(c) ? 0 : c > 4095 ? 4095 : (uint32_t)(c + 0.5f);
}

void board_init(void)
{
    /* First of all: laser off, driven rather than floating */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;
    pin_write(GPIOA, PIN_LASER_EN, false);
    pin_mode(GPIOA, PIN_LASER_EN, OUT);
    uint32_t why = RCC->CSR;
    powered_up = why & RCC_CSR_BORRSTF &&
                 !(why & (RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF | RCC_CSR_SFTRSTF | RCC_CSR_LPWRRSTF));
    RCC->CSR |= RCC_CSR_RMVF;
    clocks();
    pins();
    clock_start();
    converters();
    NVIC_SetPriorityGrouping(3); /* 16 levels, no sub-levels */
}

/* ---- detector samples ---- */

static void sampler(ADC_TypeDef *a, int channel, DMA_Channel_TypeDef *dma,
                    DMAMUX_Channel_TypeDef *mux, uint32_t request, uint16_t *to,
                    uint32_t interrupts)
{
    dma->CCR = 0;
    mux->CCR = request;
    dma->CPAR = (uint32_t)&a->DR;
    dma->CMAR = (uint32_t)to;
    dma->CNDTR = 2 * BLOCK;
    dma->CCR = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 |
               DMA_CCR_PL_1 | interrupts | DMA_CCR_EN;

    a->SQR1 = (uint32_t)channel << ADC_SQR1_SQ1_Pos;
    /* Start on each TIM6 update */
    a->CFGR = ADC_CFGR_JQDIS | ADC_CFGR_OVRMOD | ADC_CFGR_DMAEN | ADC_CFGR_DMACFG |
              13u << ADC_CFGR_EXTSEL_Pos | ADC_CFGR_EXTEN_0;
    a->ISR = 0x7FF;
    a->CR = ADC_CR_ADVREGEN | ADC_CR_ADSTART;
}

void sampling_start(void)
{
    /* Both converters share the trigger and are aligned, as ES0430 2.7.11
     * wants for converters that work at the same time. */
    DMA1->IFCR = 0xFF;
    /* 6.5 clocks of sampling; 24.5 for the pins with a high resistance */
    ADC1->SMPR1 = sample_time(CH_SIG_HI, 1) | sample_time(CH_PWR_MON, 1) |
                  sample_time(CH_JP1_SENSE, 3);
    ADC2->SMPR1 = sample_time(CH_SIG_LO, 1) | sample_time(CH_V5_MON, 3);
    sampler(ADC1, CH_SIG_HI, DMA1_Channel1, DMAMUX1_Channel0, 5, dma_hi,
            DMA_CCR_HTIE | DMA_CCR_TCIE);
    sampler(ADC2, CH_SIG_LO, DMA1_Channel2, DMAMUX1_Channel1, 36, dma_lo, 0);
    TIM6->PSC = 0;
    TIM6->ARR = CPU_MHZ - 1; /* 1 us */
    TIM6->CR2 = TIM_CR2_MMS_1;
    TIM6->CNT = 0;
    TIM6->CR1 = TIM_CR1_CEN;
    NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
    NVIC_SetPriority(DMA1_Channel1_IRQn, 4);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
}

/* One reading of another pin on a detector converter, fitted in after a
 * detector sample. That sample ends about 80 clocks after TIM6 restarts, and
 * the next is due at 170. A reading that takes longer only delays the next
 * sample by up to 0.4 us; it is never lost, so the two channels stay in step. */
static float between_samples(ADC_TypeDef *a, int channel)
{
    uint32_t key = board_lock();
    uint32_t t = DWT->CYCCNT;
    while ((TIM6->CNT < 84 || TIM6->CNT > 94) && DWT->CYCCNT - t < 3 * CPU_MHZ)
        ;
    a->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    a->JSQR = (uint32_t)channel << ADC_JSQR_JSQ1_Pos;
    a->CR = ADC_CR_ADVREGEN | ADC_CR_JADSTART;
    bool ok = wait_for(&a->ISR, ADC_ISR_JEOS, ADC_ISR_JEOS, 5);
    uint32_t code = a->JDR1;
    board_unlock(key);
    return ok ? (float)code * VREF / 4095.0f : NAN;
}

static float average_of_8(ADC_TypeDef *a, int channel)
{
    float sum = 0;
    for (int i = 0; i < 8; i++)
        sum += between_samples(a, channel);
    return sum / 8;
}

float board_read_jp1_v(void) { return average_of_8(ADC1, CH_JP1_SENSE); }
float board_read_5v(void) { return 2.0f * average_of_8(ADC2, CH_V5_MON); }

slow_t board_read_slow(void)
{
    slow_t r = {NAN, NAN, between_samples(ADC1, CH_PWR_MON)};
    ADC3->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    ADC3->CR = ADC_CR_ADVREGEN | ADC_CR_JADSTART;
    if (wait_for(&ADC3->ISR, ADC_ISR_JEOS, ADC_ISR_JEOS, 50)) {
        r.current_ma = (float)ADC3->JDR2 * VREF / 4095.0f * IMON_MA_PER_V;
        r.temp_ratio = (float)ADC3->JDR3 / 4095.0f;
    }
    return r;
}

/* ---- laser, pump, lights ---- */

bool board_power_up(void) { return powered_up; }
bool cover_ok(void) { return GPIOA->IDR >> PIN_COVER_OK & 1; }
bool cover_mid(void) { return GPIOB->IDR >> PIN_COVER_MID & 1; }
void laser_enable(bool on) { pin_write(GPIOA, PIN_LASER_EN, on); }
void board_laser_kill(void) { laser_enable(false); }

void laser_set(bool connected, float volts)
{
    DAC1->DHR12R2 = connected ? volts_to_code(volts) : 0;
    if (connected)
        DAC1->CR |= DAC_CR_EN2;
    else
        DAC1->CR &= ~DAC_CR_EN2; /* R22 pulls the setting to 0 V */
}

void board_base_set(uint16_t code) { DAC1->DHR12R1 = code; }

void board_pump(bool enable, float set_v)
{
    DAC2->DHR12R1 = volts_to_code(set_v);
    pin_write(GPIOA, PIN_PUMP_EN, enable);
}

void board_leds(bool measuring, bool fault)
{
    pin_write(GPIOB, PIN_LED_B, measuring);
    pin_write(GPIOB, PIN_LED_A, fault && (board_ticks & 512));
}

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

/* ---- I2C, 100 kHz, waiting in the main loop: 1 ms per flow reading ---- */

void i2c_start(void)
{
    /* A sensor that was cut off halfway may hold SDA low. Nine clocks free it. */
    GPIOA->OTYPER |= 1u << PIN_I2C_SCL;
    pin_write(GPIOA, PIN_I2C_SCL, true);
    pin_mode(GPIOA, PIN_I2C_SCL, OUT);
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

static bool i2c_transfer(uint8_t addr, const uint8_t *tx, int n_tx, uint8_t *rx, int n_rx)
{
    const uint32_t bad = I2C_ISR_NACKF | I2C_ISR_BERR | I2C_ISR_ARLO;
    uint32_t t = DWT->CYCCNT;
#define I2C_WAIT(flag) \
    while (!(I2C1->ISR & (flag))) \
        if ((I2C1->ISR & bad) || DWT->CYCCNT - t > 5000 * CPU_MHZ) \
            goto fail
    I2C1->ICR = 0x3F38;
    if (n_tx) {
        I2C1->CR2 = (uint32_t)addr << 1 | (uint32_t)n_tx << I2C_CR2_NBYTES_Pos | I2C_CR2_START;
        for (int i = 0; i < n_tx; i++) {
            I2C_WAIT(I2C_ISR_TXIS);
            I2C1->TXDR = tx[i];
        }
        I2C_WAIT(I2C_ISR_TC);
    }
    if (n_rx) {
        I2C1->CR2 = (uint32_t)addr << 1 | (uint32_t)n_rx << I2C_CR2_NBYTES_Pos |
                    I2C_CR2_RD_WRN | I2C_CR2_START;
        for (int i = 0; i < n_rx; i++) {
            I2C_WAIT(I2C_ISR_RXNE);
            rx[i] = (uint8_t)I2C1->RXDR;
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

/* ---- memory card ---- */

void bus_fast(bool fast)
{
    SPI2->CR1 = 0;
    SPI2->CR2 = 7u << SPI_CR2_DS_Pos | SPI_CR2_FRXTH; /* 8 bits */
    /* 85 MHz / 8 = 10.6 MHz, or / 256 = 332 kHz */
    SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (fast ? 2u : 7u) << SPI_CR1_BR_Pos;
    SPI2->CR1 |= SPI_CR1_SPE;
}

void bus_select(bool on) { pin_write(GPIOB, PIN_SD_CS, !on); }

uint8_t bus_byte(uint8_t out)
{
    volatile uint8_t *data = (volatile uint8_t *)&SPI2->DR;
    *data = out;
    while (!(SPI2->SR & SPI_SR_RXNE))
        ;
    return *data;
}

/* ---- flash: settings, and the state of the cover switches ---- */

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

const void *board_stored_config(void)
{
    static const uint8_t nothing[512];
    return page_readable(CONFIG_PAGE) ? (const void *)CONFIG_ADDR : nothing;
}

bool board_store_config(const void *data, uint32_t len)
{
    if (len > 2048 || !flash_open())
        return false;
    flash_erase(CONFIG_PAGE);
    for (uint32_t i = 0; i < len; i += 8) {
        uint32_t w[2] = {0xFFFFFFFF, 0xFFFFFFFF};
        memcpy(w, (const uint8_t *)data + i, len - i < 8 ? len - i : 8);
        flash_write(CONFIG_ADDR + i, w[0], w[1]);
    }
    flash_close();
    return page_readable(CONFIG_PAGE) && memcmp((const void *)CONFIG_ADDR, data, len) == 0;
}

#define COVER_LOG ((const uint32_t(*)[2])COVER_ADDR)

bool board_cover_needed(void)
{
    return !page_readable(COVER_PAGE) || cover_log_needed(COVER_LOG);
}

bool board_store_cover_needed(bool needed)
{
    int i = page_readable(COVER_PAGE) ? cover_log_next(COVER_LOG) : COVER_RECORDS;
    uint32_t w = needed ? COVER_NEEDED : COVER_FINE;
    if (!flash_open())
        return false;
    if (i == COVER_RECORDS) {
        flash_erase(COVER_PAGE);
        i = 0;
    }
    flash_write(COVER_ADDR + 8u * (uint32_t)i, w, w);
    flash_close();
    return page_readable(COVER_PAGE) && COVER_LOG[i][0] == w && COVER_LOG[i][1] == w;
}
