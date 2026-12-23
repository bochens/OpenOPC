/* Register-level code for the STM32G431CB on Nano's board. Names and bits
 * follow ST's reference manual RM0440. Much of it is as in Light's
 * firmware/board/board.c. */
#include "design.h"
#include "board.h"
#include "cover_log.h"
#include "pins.h"
#include <math.h>
#include <string.h>

/* In the first part of the memory, which the converters' DMA can surely reach */
uint16_t dma_hi[2 * BLOCK] __attribute__((section(".dma")));
uint16_t dma_lo[2 * BLOCK] __attribute__((section(".dma")));
volatile uint32_t board_ticks;
static volatile uint32_t fan_pulses;

#define CPU_MHZ 170u
#define VREF 3.3f
#define FAN_STEPS 512u         /* 332 kHz */
/* The last 4 KB of the 128 KB, kept free by the linker script */
#define COVER_PAGE 62u
#define CONFIG_PAGE 63u
#define COVER_ADDR (FLASH_BASE + COVER_PAGE * 2048u)
#define CONFIG_ADDR (FLASH_BASE + CONFIG_PAGE * 2048u)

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
typedef enum { NONE = 0, UP = 1, DOWN = 2 } pull_t;
static void pin_pull(GPIO_TypeDef *g, int pin, pull_t p)
{
    g->PUPDR = (g->PUPDR & ~(3u << (2 * pin))) | (uint32_t)p << (2 * pin);
}
static void pin_mode(GPIO_TypeDef *g, int pin, pin_mode_t m)
{
    g->MODER = (g->MODER & ~(3u << (2 * pin))) | (uint32_t)m << (2 * pin);
}
static void pin_write(GPIO_TypeDef *g, int pin, bool high)
{
    g->BSRR = high ? 1u << pin : 1u << (pin + 16);
}
static void pin_af(GPIO_TypeDef *g, int pin, uint32_t af)
{
    g->AFR[pin / 8] = (g->AFR[pin / 8] & ~(15u << (4 * (pin % 8)))) | af << (4 * (pin % 8));
    pin_mode(g, pin, AF);
}
static bool pin_read(GPIO_TypeDef *g, int pin) { return g->IDR >> pin & 1; }

/* ---- watchdog ---- */

/* Runs from its own oscillator, 250 ms. A reset lets LASER_EN go, and R25 and
 * R26 on the board pull the laser's enable line low. */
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
    PWR->CR3 |= PWR_CR3_UCPD_DBDIS; /* no USB-C pull-downs */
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

    /* 48 MHz for USB, trimmed by the computer's 1 ms ticks */
    RCC->CRRCR |= RCC_CRRCR_HSI48ON;
    while (!(RCC->CRRCR & RCC_CRRCR_HSI48RDY))
        ;
    RCC->APB1ENR1 |= RCC_APB1ENR1_CRSEN | RCC_APB1ENR1_TIM3EN | RCC_APB1ENR1_TIM6EN |
                     RCC_APB1ENR1_TIM7EN | RCC_APB1ENR1_USBEN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN | RCC_AHB2ENR_DAC1EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN | RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN; /* listens to USB after reset */
}

static void pins(void)
{
    /* All other pins stay as after reset: analog, no pull. */
    pin_mode(GPIOA, PIN_COVER_OK, IN);
    pin_mode(GPIOB, PIN_COVER_MID, IN);
    pin_mode(GPIOB, PIN_COVER_MID2, IN);
    pin_mode(GPIOC, PIN_FAN_FG, IN);
    pin_write(GPIOA, PIN_LED_A, false);
    pin_pull(GPIOA, PIN_LED_A, NONE);
    pin_mode(GPIOA, PIN_LED_A, OUT);
    pin_write(GPIOB, PIN_FAN_EN, false);
    pin_mode(GPIOB, PIN_FAN_EN, OUT);
    TIM3->PSC = 0;
    TIM3->ARR = FAN_STEPS - 1;
    TIM3->CCR1 = FAN_STEPS;                             /* slowest fan */
    TIM3->CCMR1 = 6u << TIM_CCMR1_OC1M_Pos | TIM_CCMR1_OC1PE; /* high while below CCR1 */
    TIM3->CCER = TIM_CCER_CC1E;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 = TIM_CR1_CEN | TIM_CR1_ARPE;
    pin_af(GPIOA, PIN_FAN_SET, 2);
    pin_pull(GPIOA, PIN_UART_RX, UP); /* quiet when nothing is plugged in */
    pin_af(GPIOA, PIN_UART_RX, 7);
    pin_write(GPIOA, PIN_UART_TX, true);
    pin_af(GPIOA, PIN_UART_TX, 7);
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

static uint32_t sample_time(int channel, uint32_t code)
{
    return code << (3 * (channel % 10)); /* SMPR1 for channels 0 to 9, SMPR2 above */
}

static void converters(void)
{
    /* 170 / 4 = 42.5 MHz: 0.29 us per conversion plus sampling */
    ADC12_COMMON->CCR = ADC_CCR_CKMODE | ADC_CCR_VSENSESEL;
    adc_on(ADC1);
    adc_on(ADC2);
    /* 6.5 clocks of sampling; 24.5 for the pins with a high resistance; 247.5
     * for the temperature sensor, which needs 5 us */
    ADC1->SMPR1 = sample_time(CH_SIG_HI, 1) | sample_time(CH_LASV_MON, 3) |
                  sample_time(CH_PWR_MON, 1);
    ADC1->SMPR2 = sample_time(CH_LASER_IMON, 1) | sample_time(CH_TEMP, 6);
    ADC2->SMPR1 = sample_time(CH_SIG_LO, 1) | sample_time(CH_V5_MON, 3);
    ADC1->CFGR = ADC2->CFGR = ADC_CFGR_JQDIS | ADC_CFGR_OVRMOD;

    /* With output buffer. It can't go below 0.2 V, which is not needed. */
    DAC1->MCR = 2u << DAC_MCR_HFSEL_Pos;
    DAC1->DHR12R1 = 0;
    DAC1->DHR12R2 = 0;
    DAC1->CR = DAC_CR_EN1; /* LASER_SET stays disconnected */
    delay_us(150);         /* the temperature sensor starts */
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
    pin_write(GPIOB, PIN_LASER_EN, false);
    pin_mode(GPIOB, PIN_LASER_EN, OUT);
    clocks();
    pins();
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
    DMA1->IFCR = 0xFF;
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
 * sample by up to 0.4 us; it is never lost, so the two channels stay in step.
 * pause: for readings longer than that, both channels wait. */
static float between_samples(ADC_TypeDef *a, int channel, bool pause)
{
    uint32_t key = board_lock();
    uint32_t t = DWT->CYCCNT, run = TIM6->CR1;
    while ((TIM6->CNT < 84 || TIM6->CNT > 94) && DWT->CYCCNT - t < 3 * CPU_MHZ)
        ;
    if (pause)
        TIM6->CR1 = 0;
    a->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    a->JSQR = (uint32_t)channel << ADC_JSQR_JSQ1_Pos;
    a->CR = ADC_CR_ADVREGEN | ADC_CR_JADSTART;
    bool ok = wait_for(&a->ISR, ADC_ISR_JEOS, ADC_ISR_JEOS, 10);
    uint32_t code = a->JDR1;
    if (pause)
        TIM6->CR1 = run;
    board_unlock(key);
    return ok ? (float)code * VREF / 4095.0f : NAN;
}

float board_read_5v(void)
{
    float sum = 0;
    for (int i = 0; i < 8; i++)
        sum += between_samples(ADC2, CH_V5_MON, false);
    return HALVED * sum / 8;
}

/* Each chip carries two readings that ST took at a supply of 3.0 V. */
float board_read_temp(void)
{
    const float cal30 = *(const volatile uint16_t *)0x1FFF75A8;
    const float cal130 = *(const volatile uint16_t *)0x1FFF75CA;
    float code = between_samples(ADC1, CH_TEMP, true) / 3.0f * 4095.0f;
    float c = 30.0f + 100.0f * (code - cal30) / (cal130 - cal30);
    return c > -50 && c < 150 ? c : NAN;
}

/* ---- laser ---- */

/* COVER_MID2 floats when both switches are open. So pull it one way, let go
 * and read, then the other way. A wire that some switch still holds goes back
 * at once (330 kohm and some 20 pF: 7 us). The pulls are 40 kohm inside the
 * chip and act through 330 kohm, so they can't raise the enable line. */
static void look_at_lid(laser_in_t *in)
{
    pin_pull(GPIOB, PIN_COVER_MID2, DOWN);
    delay_us(30);
    pin_pull(GPIOB, PIN_COVER_MID2, NONE);
    delay_us(40);
    bool after_down = pin_read(GPIOB, PIN_COVER_MID2);
    pin_pull(GPIOB, PIN_COVER_MID2, UP);
    delay_us(30);
    pin_pull(GPIOB, PIN_COVER_MID2, NONE);
    delay_us(40);
    bool after_up = pin_read(GPIOB, PIN_COVER_MID2);
    in->sw1_open = in->cover_mid && !after_down;
    in->sw2_open = in->cover_mid && after_up;
    in->lid_fresh = true;
}

void board_read_laser(laser_in_t *in, bool want_lid)
{
    *in = (laser_in_t){
        .cover_ok = pin_read(GPIOA, PIN_COVER_OK),
        .cover_mid = pin_read(GPIOB, PIN_COVER_MID),
        .cover_mid2 = pin_read(GPIOB, PIN_COVER_MID2),
        .current_ma = between_samples(ADC1, CH_LASER_IMON, false) * IMON_MA_PER_V,
        .monitor_v = between_samples(ADC1, CH_PWR_MON, false),
        .supply_v = between_samples(ADC1, CH_LASV_MON, false) * HALVED,
    };
    if (want_lid)
        look_at_lid(in);
}

void laser_line(laser_line_t line)
{
    pin_write(GPIOB, PIN_LASER_EN, line == LINE_HIGH);
    pin_mode(GPIOB, PIN_LASER_EN, line == LINE_LET_GO ? IN : OUT);
}

void laser_set(bool connected, float volts)
{
    DAC1->DHR12R2 = connected ? volts_to_code(volts) : 0;
    if (connected)
        DAC1->CR |= DAC_CR_EN2;
    else
        DAC1->CR &= ~DAC_CR_EN2; /* R30 pulls the setting to 0 V */
}

void board_laser_kill(void)
{
    uint32_t key = board_lock();
    pin_write(GPIOB, PIN_LASER_EN, false);
    laser_set(false, 0);
    board_unlock(key);
}

/* ---- offset, fan, light ---- */

void board_base_set(uint16_t code) { DAC1->DHR12R1 = code; }

void board_fan(bool enable, float volts)
{
    float share = (FAN_V_AT_0 - volts) / FAN_V_PER_V / VREF;
    TIM3->CCR1 = share < 0 ? 0 : share > 1 ? FAN_STEPS : (uint32_t)(share * FAN_STEPS + 0.5f);
    pin_write(GPIOB, PIN_FAN_EN, enable);
}

void fan_pulse_interrupt(void)
{
    EXTI->PR1 = 1u << PIN_FAN_FG;
    fan_pulses++;
}
uint32_t board_fan_pulses(void) { return fan_pulses; }

void board_light(bool on) { pin_write(GPIOA, PIN_LED_A, on); }

/* ---- timers and interrupts ---- */

void ms_timer_start(void)
{
    TIM7->PSC = CPU_MHZ - 1;
    TIM7->ARR = 999;
    TIM7->EGR = TIM_EGR_UG;
    TIM7->SR = 0;
    TIM7->DIER = TIM_DIER_UIE;
    TIM7->CR1 = TIM_CR1_CEN;
    NVIC_SetPriority(TIM7_IRQn, 1);
    NVIC_EnableIRQ(TIM7_IRQn);
}

void pin_interrupts_start(void)
{
    SYSCFG->EXTICR[2] &= ~SYSCFG_EXTICR3_EXTI8; /* line 8 from port A */
    SYSCFG->EXTICR[3] = (SYSCFG->EXTICR[3] & ~SYSCFG_EXTICR4_EXTI13) | SYSCFG_EXTICR4_EXTI13_PC;
    EXTI->FTSR1 |= 1u << PIN_COVER_OK | 1u << PIN_FAN_FG;
    EXTI->PR1 = 1u << PIN_COVER_OK | 1u << PIN_FAN_FG;
    EXTI->IMR1 |= 1u << PIN_COVER_OK | 1u << PIN_FAN_FG;
    NVIC_SetPriority(EXTI9_5_IRQn, 0);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_SetPriority(EXTI15_10_IRQn, 10);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}

/* ---- flash: settings, and the state of the lid switches ---- */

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

static void flash_open(void)
{
    watchdog_feed();
    FLASH->KEYR = 0x45670123;
    FLASH->KEYR = 0xCDEF89AB;
    FLASH->ACR &= ~FLASH_ACR_DCEN;
    FLASH->SR = FLASH->SR; /* clear old errors */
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
    static const uint8_t nothing[256];
    return page_readable(CONFIG_PAGE) ? (const void *)CONFIG_ADDR : nothing;
}

bool board_store_config(const void *data, uint32_t len)
{
    if (len > 2048)
        return false;
    flash_open();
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
    flash_open();
    if (i == COVER_RECORDS) {
        flash_erase(COVER_PAGE);
        i = 0;
    }
    flash_write(COVER_ADDR + 8u * (uint32_t)i, w, w);
    flash_close();
    return page_readable(COVER_PAGE) && COVER_LOG[i][0] == w && COVER_LOG[i][1] == w;
}
