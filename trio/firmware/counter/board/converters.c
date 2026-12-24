/* The three converters ADS9224R: six channels, 16 bits, 3 million samples a
 * second, all at the same moment.
 *
 * Two timers make the signals. TIM2 counts 80 ticks of 4.17 ns for a sample:
 *
 *   tick  0        4        8       11 or 12      ...      73      80 = 0
 *   CS    rises              falls   16 clocks of 60 MHz            rises
 *   CONVST         rises (now all six hold their voltage), falls at 44
 *
 * TIM1 makes the 16 clocks each time TIM2 tells it to. What comes out is the
 * sample before this one (the data sheet's "zone 2 transfer").
 *
 * At 60 MHz the way there and back takes too long to read the data with our
 * own clock. So each converter sends the clock back with its data (STROBE,
 * "clock re-timer"), and six SPI parts of this chip listen, one per channel.
 * CS goes to all of them too, so every sample starts anew and a disturbed one
 * can't shift the rest. DMA writes the samples into counter_past.
 *
 * How long TIM1 takes to react is measured: at the start the converters send
 * a fixed pattern, and the program tries all moments for the clocks and takes
 * the middle of those that work. */
#include "counter.h"
#include "pins.h"
#include <string.h>

enum { TICKS = 80, BLOCK_SAMPLES = 64, RING_BYTES = HISTORY * 2, FIRST_DMA = 0 };
#define PATTERN 0xA55A         /* the converter's own */

static const struct {
    SPI_TypeDef *spi;
    uint8_t request;
    GPIO_TypeDef *clock, *data, *select;
    uint8_t clock_pin, clock_af, data_pin, data_af, select_pin, select_af;
} channel[SENSORS] = {
    [RING] = {SPI1, HPDMA1_REQUEST_SPI1_RX, GPIOF, GPIOA, GPIOA, 7, 5, 7, 5, 15, 5},
    [SIDE45] = {SPI2, HPDMA1_REQUEST_SPI2_RX, GPIOB, GPIOG, GPIOB, 10, 5, 8, 5, 4, 7},
    [SIDE90] = {SPI3, HPDMA1_REQUEST_SPI3_RX, GPIOC, GPIOC, GPIOD, 10, 6, 12, 6, 7, 6},
    [SIDE135] = {SPI4, HPDMA1_REQUEST_SPI4_RX, GPIOE, GPIOE, GPIOE, 12, 5, 14, 5, 11, 5},
    [TILTED] = {SPI5, HPDMA1_REQUEST_SPI5_RX, GPIOG, GPIOG, GPIOA, 12, 5, 2, 5, 3, 5},
    [VIOLET] = {SPI6, HPDMA1_REQUEST_SPI6_RX, GPIOA, GPIOG, GPIOA, 5, 8, 14, 5, 0, 5},
};

/* What DMA reads at the end of the ring to begin it again */
static struct { uint32_t size, to, next; } again[SENSORS] __attribute__((aligned(256)));
static uint64_t taken;
static volatile bool fault;

static DMA_Channel_TypeDef *dma(int c)
{
    return (DMA_Channel_TypeDef *)(HPDMA1_Channel0_BASE + 0x80u * (unsigned)(FIRST_DMA + c));
}

/* Samples in the ring since it last began */
static uint32_t place(int c) { return (dma(c)->CDAR - (uint32_t)(uintptr_t)counter_past[c]) / 2 % HISTORY; }

/* ---- the converters' registers ---- */

static void pins_by_hand(void)
{
    pin_set(ADC_CS, true);
    pin_set(ADC_SCLK, false);
    pin_set(ADC_CONVST, true); /* has to be high for this */
    pin_set(ADC_SDI, false);
    pin_mode(ADC_CS, PIN_OUT, 0, PULL_NONE);
    pin_mode(ADC_SCLK, PIN_OUT, 0, PULL_NONE);
    pin_mode(ADC_CONVST, PIN_OUT, 0, PULL_NONE);
    pin_mode(ADC_SDI, PIN_OUT, 0, PULL_NONE);
    delay_ns(1000);
}

static void pins_by_timer(void)
{
    pin_set(ADC_SDI, false);   /* low: no command, only samples */
    pin_mode(ADC_CS, PIN_PART, GPIO_AF1_TIM2, PULL_NONE);
    pin_mode(ADC_CONVST, PIN_PART, GPIO_AF1_TIM2, PULL_NONE);
    pin_mode(ADC_SCLK, PIN_PART, GPIO_AF1_TIM1, PULL_NONE);
}

/* To all three at once */
static void write_register(unsigned address, unsigned value)
{
    unsigned word = 1u << 12 | address << 8 | value;
    pin_set(ADC_CS, false);
    delay_ns(100);
    for (int bit = 15; bit >= 0; bit--) {
        pin_set(ADC_SDI, word >> bit & 1);
        delay_ns(100);
        pin_set(ADC_SCLK, true);
        delay_ns(100);
        pin_set(ADC_SCLK, false);
    }
    delay_ns(100);
    pin_set(ADC_CS, true);
    delay_ns(200);
}

static void configure(bool pattern)
{
    pins_by_hand();
    write_register(1, 0);      /* everything has power */
    write_register(3, 0);      /* one data line per channel */
    write_register(4, 0);      /* STROBE follows our clock */
    write_register(6, 0);      /* no averaging */
    write_register(5, 1u << 5 | (pattern ? 1u << 1 : 0)); /* READY stays quiet, as advised for zone 2 */
    write_register(2, 2u << 4); /* data with STROBE */
}

/* ---- timers ---- */

static void timers_start(unsigned clocks_at)
{
    TIM2->CR1 = 0;
    TIM2->ARR = TICKS - 1;
    TIM2->CCR1 = clocks_at;
    TIM2->CCR2 = 8;
    TIM2->CCR3 = 4;
    TIM2->CCR4 = 44;
    /* 1: high from CCR1 on, only for TIM1. 2: high until CCR2.
     * 3: high from CCR3 on and (mode 13) while 4 is: until CCR4 */
    TIM2->CCMR1 = 7u << TIM_CCMR1_OC1M_Pos | 6u << TIM_CCMR1_OC2M_Pos;
    TIM2->CCMR2 = 5u << TIM_CCMR2_OC3M_Pos | TIM_CCMR2_OC3M_3 | 6u << TIM_CCMR2_OC4M_Pos;
    TIM2->CCER = TIM_CCER_CC2E | TIM_CCER_CC3E;
    TIM2->CR2 = 4u << TIM_CR2_MMS_Pos; /* tells the others about 1 */
    TIM2->EGR = TIM_EGR_UG;

    TIM1->CR1 = TIM_CR1_OPM;   /* stops after RCR + 1 rounds */
    TIM1->SMCR = 0;
    TIM1->ARR = 3;
    TIM1->RCR = 15;
    TIM1->CCR1 = 2;            /* low for 2 ticks, high for 2 */
    TIM1->CCMR1 = 7u << TIM_CCMR1_OC1M_Pos;
    TIM1->CCER = TIM_CCER_CC1E;
    TIM1->BDTR = TIM_BDTR_MOE;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->SMCR = 1u << TIM_SMCR_TS_Pos; /* input 1: TIM2 */
    TIM1->SMCR |= 6u << TIM_SMCR_SMS_Pos; /* start when it rises */
    pins_by_timer();
    TIM2->CR1 = TIM_CR1_CEN;
}

static void timers_stop(void)
{
    TIM2->CR1 = 0;
    delay_ns(1000);            /* the last 16 clocks */
    TIM1->SMCR = 0;
    pins_by_hand();
}

/* ---- receivers ---- */

static void receivers_start(void)
{
    for (int c = 0; c < SENSORS; c++) {
        SPI_TypeDef *s = channel[c].spi;
        DMA_Channel_TypeDef *d = dma(c);
        s->CR1 = 0;
        s->IFCR = SPI_IFCR_OVRC | SPI_IFCR_EOTC | SPI_IFCR_SUSPC | SPI_IFCR_MODFC | SPI_IFCR_UDRC;
        s->CR2 = 0;            /* without end */
        /* 16 bits, two samples at once for DMA */
        s->CFG1 = 15u << SPI_CFG1_DSIZE_Pos | 1u << SPI_CFG1_FTHLV_Pos | SPI_CFG1_RXDMAEN;
        /* listens only, selected by its pin, takes a bit when the clock falls */
        s->CFG2 = SPI_CFG2_COMM_1 | SPI_CFG2_CPHA;

        again[c].size = RING_BYTES;
        again[c].to = (uint32_t)(uintptr_t)counter_past[c];
        again[c].next = DMA_CLLR_UB1 | DMA_CLLR_UDA | DMA_CLLR_ULL | ((uint32_t)(uintptr_t)&again[c] & DMA_CLLR_LA_Msk);
        dma_stop(d);
        d->CTR1 = 2u << DMA_CTR1_SDW_LOG2_Pos | 2u << DMA_CTR1_DDW_LOG2_Pos | DMA_CTR1_DINC | DMA_CTR1_SSEC |
                  DMA_CTR1_DSEC;
        d->CTR2 = (uint32_t)channel[c].request << DMA_CTR2_REQSEL_Pos;
        d->CBR1 = again[c].size;
        d->CSAR = (uint32_t)(uintptr_t)&s->RXDR;
        d->CDAR = again[c].to;
        d->CLBAR = (uint32_t)(uintptr_t)again & DMA_CLBAR_LBA_Msk;
        d->CLLR = again[c].next;
    }
    SCB_CleanDCache_by_Addr(again, sizeof again);
    for (int c = 0; c < SENSORS; c++) {
        dma(c)->CCR = 3u << DMA_CCR_PRIO_Pos;
        dma(c)->CCR |= DMA_CCR_EN;
        channel[c].spi->CR1 = SPI_CR1_SPE;
    }
}

static void receivers_stop(void)
{
    for (int c = 0; c < SENSORS; c++) {
        dma_stop(dma(c));
        channel[c].spi->CR1 = 0;
        channel[c].spi->CFG1 = 0;
    }
}

/* ---- finding the right moment for the clocks ---- */

static bool pattern_ok(unsigned clocks_at)
{
    enum { TRY = 512 };
    bool ok = true;
    for (int c = 0; c < SENSORS; c++) {
        memset(counter_past[c], 0, TRY * 2);
        SCB_CleanInvalidateDCache_by_Addr(counter_past[c], TRY * 2);
    }
    receivers_start();
    timers_start(clocks_at);
    delay_ns(TRY / 3 * 1000 - 5000); /* a little less than TRY samples */
    timers_stop();
    delay_ns(1000);
    for (int c = 0; c < SENSORS; c++) {
        if (place(c) < TRY / 2 || place(c) != place(0))
            ok = false;
    }
    receivers_stop();
    for (int c = 0; c < SENSORS; c++) {
        SCB_InvalidateDCache_by_Addr(counter_past[c], TRY * 2);
        for (int n = 2; n < TRY / 2; n++) { /* the first is from before */
            if ((uint16_t)counter_past[c][n] != PATTERN)
                ok = false;
        }
    }
    return ok;
}

/* The middle of the longest run of moments that work, or -1 */
static int find_moment(void)
{
    int best = 0, from = 0, run = 0;
    for (int t = 1; t < 16; t++) {
        run = pattern_ok((unsigned)t) ? run + 1 : 0;
        if (run > best) {
            best = run;
            from = t - run + 1;
        }
    }
    return best >= 3 ? from + (best - 1) / 2 : -1; /* one tick to spare on each side */
}

/* ---- samples ---- */

/* Some 23 000 times a second, when the timer TIM15 says that a block is due,
 * and later if finding particles took long */
void TIM15_IRQHandler(void)
{
    TIM15->SR = 0;
    /* TRIG was high all the time: it is now, and has not fallen since */
    bool counts = pin_get(TRIG) && !(EXTI->FPR1 & 1u << 11);
    EXTI->FPR1 = 1u << 11;
    if (fault)
        return;
    uint32_t p[SENSORS], begin = (uint32_t)(taken % HISTORY), most = 0, least = HISTORY;
    uint32_t key = __get_PRIMASK();
    __disable_irq();           /* read the six in one go */
    for (int c = 0; c < SENSORS; c++)
        p[c] = place(c);
    __set_PRIMASK(key);
    for (int c = 0; c < SENSORS; c++) {
        uint32_t there = (p[c] - begin) % HISTORY, off = (p[c] - p[0]) % HISTORY;
        least = there < least ? there : least;
        most = there > most ? there : most;
        /* All six run on one clock. If one is behind, it lost samples. */
        if (off > 16 && off < HISTORY - 16)
            fault = true;
        if (channel[c].spi->SR & SPI_SR_OVR || dma(c)->CSR & (DMA_CSR_DTEF | DMA_CSR_ULEF | DMA_CSR_USEF))
            fault = true;
    }
    if (most > HISTORY / 4 * 3)
        fault = true;          /* too late: old samples may be overwritten */
    if (fault)
        return;
    least -= least < 8 ? least : 8; /* the last ones may still be on their way to the memory */
    for (; least >= BLOCK_SAMPLES; least -= BLOCK_SAMPLES) {
        for (int c = 0; c < SENSORS; c++)
            SCB_InvalidateDCache_by_Addr(&counter_past[c][taken % HISTORY], BLOCK_SAMPLES * 2);
        taken += BLOCK_SAMPLES;
        counter_block(taken, counts);
    }
}

bool converters_fault(void) { return fault; }

void converters_stop(void)
{
    NVIC_DisableIRQ(TIM15_IRQn);
    TIM15->CR1 = 0;
    timers_stop();
    receivers_stop();
}

static void parts_start(void)
{
    static bool done;
    if (done)
        return;
    done = true;
    RCC->APB1ENSR1 = RCC_APB1ENSR1_TIM2ENS | RCC_APB1ENSR1_SPI2ENS | RCC_APB1ENSR1_SPI3ENS;
    RCC->APB2ENSR = RCC_APB2ENSR_TIM1ENS | RCC_APB2ENSR_TIM15ENS | RCC_APB2ENSR_SPI1ENS | RCC_APB2ENSR_SPI4ENS |
                    RCC_APB2ENSR_SPI5ENS;
    RCC->APB4ENSR1 = RCC_APB4ENSR1_SPI6ENS;
    (void)RCC->APB4ENR1;
    static const uint32_t protect[] = {RIF_RISC_PERIPH_INDEX_SPI1, RIF_RISC_PERIPH_INDEX_SPI2, RIF_RISC_PERIPH_INDEX_SPI3,
                                       RIF_RISC_PERIPH_INDEX_SPI4, RIF_RISC_PERIPH_INDEX_SPI5, RIF_RISC_PERIPH_INDEX_SPI6};
    for (int c = 0; c < SENSORS; c++) {
        HAL_RIF_RISC_SetSlaveSecureAttributes(protect[c], RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV);
        dma_open(dma(c), (unsigned)(FIRST_DMA + c));
        pin_mode(channel[c].clock, channel[c].clock_pin, PIN_PART, channel[c].clock_af, PULL_NONE);
        pin_mode(channel[c].data, channel[c].data_pin, PIN_PART, channel[c].data_af, PULL_NONE);
        pin_mode(channel[c].select, channel[c].select_pin, PIN_PART, channel[c].select_af, PULL_NONE);
    }
    pin_mode(TRIG, PIN_IN, 0, PULL_DOWN);
    EXTI->EXTICR[2] = (EXTI->EXTICR[2] & ~(0xFFu << 24)) | 1u << 24; /* line 11 is port B */
    EXTI->FTSR1 |= 1u << 11;

    pins_by_hand();
    pin_set(ADC_RST, true);
    pin_mode(ADC_RST, PIN_OUT, 0, PULL_NONE);
    HAL_Delay(150);            /* until their references are steady */
}

bool converters_start(void)
{
    static int moment = -1;
    parts_start();
    if (moment < 0) {
        configure(true);
        moment = find_moment();
        if (moment < 0)
            return false;
    }
    configure(false);
    memset(counter_past, 0, sizeof(int16_t) * SENSORS * HISTORY);
    SCB_CleanInvalidateDCache_by_Addr(counter_past, sizeof(int16_t) * SENSORS * HISTORY);
    taken = 0;
    fault = false;
    receivers_start();
    TIM15->PSC = 0;
    TIM15->ARR = BLOCK_SAMPLES * TICKS - 1;
    TIM15->EGR = TIM_EGR_UG;
    TIM15->SR = 0;
    TIM15->DIER = TIM_DIER_UIE;
    EXTI->FPR1 = 1u << 11;
    NVIC_ClearPendingIRQ(TIM15_IRQn);
    NVIC_SetPriority(TIM15_IRQn, URGENT_SAMPLES);
    NVIC_EnableIRQ(TIM15_IRQn);
    timers_start((unsigned)moment);
    TIM15->CR1 = TIM_CR1_CEN;
    return true;
}
