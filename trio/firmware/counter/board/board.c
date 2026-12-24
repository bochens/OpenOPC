/* Pins, screen, buttons, LEDs and the watchdog */
#include "board.h"
#include "counter_board.h"
#include "pins.h"

#define SCREEN_DMA HPDMA1_Channel8
#define SCREEN_HZ 2000000u     /* the screen's limit */

void SysTick_Handler(void) { HAL_IncTick(); }
uint32_t board_ms(void) { return HAL_GetTick(); }

void delay_ns(uint32_t ns)
{
    uint32_t from = DWT->CYCCNT, n = (uint32_t)((uint64_t)ns * SystemCoreClock / 1000000000u) + 1;
    while (DWT->CYCCNT - from < n)
        ;
}

void pin_mode(GPIO_TypeDef *port, unsigned pin, unsigned mode, unsigned function, unsigned pull)
{
    volatile uint32_t *af = &port->AFR[pin / 8];
    port->OSPEEDR |= 3u << (2 * pin);
    port->PUPDR = (port->PUPDR & ~(3u << (2 * pin))) | pull << (2 * pin);
    *af = (*af & ~(15u << (4 * (pin % 8)))) | function << (4 * (pin % 8));
    port->MODER = (port->MODER & ~(3u << (2 * pin))) | mode << (2 * pin);
}

void dma_open(DMA_Channel_TypeDef *ch, unsigned index)
{
    HPDMA1->SECCFGR |= 1u << index;
    HPDMA1->PRIVCFGR |= 1u << index;
    ch->CCIDCFGR = DMA_CCIDCFGR_CFEN | 1u << DMA_CCIDCFGR_SCID_Pos; /* acts in the name of the core */
}

void dma_stop(DMA_Channel_TypeDef *ch)
{
    if (ch->CCR & DMA_CCR_EN) {
        uint32_t from = board_ms();
        ch->CCR |= DMA_CCR_SUSP;
        while (!(ch->CSR & (DMA_CSR_SUSPF | DMA_CSR_IDLEF)) && board_ms() - from < 2)
            ;
    }
    ch->CCR |= DMA_CCR_RESET;
    ch->CFCR = DMA_CFCR_TCF | DMA_CFCR_HTF | DMA_CFCR_DTEF | DMA_CFCR_ULEF | DMA_CFCR_USEF | DMA_CFCR_SUSPF |
               DMA_CFCR_TOF;
}

/* ---- watchdog ---- */

void watchdog_start(void)
{
    IWDG->KR = 0xCCCC;
    IWDG->KR = 0x5555;
    IWDG->PR = 6;              /* 32 kHz / 256 */
    IWDG->RLR = 1000;          /* 8 s. Starting a bad card can take 3 */
    while (IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU))
        ;
    IWDG->KR = 0xAAAA;
}

void watchdog_feed(void) { IWDG->KR = 0xAAAA; }

/* ---- start ---- */

static void screen_start(void)
{
    pin_set(SCREEN_CS, false);
    pin_set(SCREEN_DISP, false);
    pin_set(SCREEN_LIGHT, false);
    pin_mode(SCREEN_CS, PIN_OUT, 0, PULL_NONE);
    pin_mode(SCREEN_DISP, PIN_OUT, 0, PULL_NONE);
    pin_mode(SCREEN_LIGHT, PIN_OUT, 0, PULL_NONE);
    pin_set(SCREEN_5V, true);
    pin_mode(SCREEN_5V, PIN_OUT, 0, PULL_NONE);
    /* A clock pulse for each of the 8 bits and none for start and stop bit,
     * lowest bit first, taken over when the clock rises */
    RCC->APB2ENSR = RCC_APB2ENSR_USART10ENS;
    (void)RCC->APB2ENR;
    USART10->BRR = BUS_HZ / SCREEN_HZ;
    USART10->CR2 = USART_CR2_CLKEN | USART_CR2_LBCL;
    USART10->CR3 = USART_CR3_DMAT;
    USART10->CR1 = USART_CR1_TE | USART_CR1_UE;
    pin_mode(SCREEN_SCK, PIN_PART, GPIO_AF6_USART10, PULL_NONE);
    pin_mode(SCREEN_MOSI, PIN_PART, GPIO_AF6_USART10, PULL_NONE);
    dma_open(SCREEN_DMA, 8);
}

void board_start(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    RCC->AHB4ENSR = RCC_AHB4ENSR_GPIOAENS | RCC_AHB4ENSR_GPIOBENS | RCC_AHB4ENSR_GPIOCENS | RCC_AHB4ENSR_GPIODENS |
                    RCC_AHB4ENSR_GPIOEENS | RCC_AHB4ENSR_GPIOFENS | RCC_AHB4ENSR_GPIOGENS;
    (void)RCC->AHB4ENR;
    RCC->AHB5ENSR = RCC_AHB5ENSR_HPDMA1ENS;
    (void)RCC->AHB5ENR;
    HAL_PWREx_DisableVddIO2(); /* has no supply on this board; ST's start-up code says it has */
    HAL_PWREx_EnableVddIO3();
    HAL_PWREx_EnableVddIO4();
    HAL_PWREx_EnableVddIO5();

    pin_set(LED_C, false);
    pin_set(LED_D, false);
    pin_mode(LED_C, PIN_OUT, 0, PULL_NONE);
    pin_mode(LED_D, PIN_OUT, 0, PULL_NONE);
    pin_mode(BUTTON_1, PIN_IN, 0, PULL_UP);
    pin_mode(BUTTON_2, PIN_IN, 0, PULL_UP);
    pin_mode(BUTTON_3, PIN_IN, 0, PULL_UP);
    screen_start();
}

void board_leds(bool measuring, bool fault)
{
    pin_set(LED_C, measuring);
    pin_set(LED_D, fault);
}

unsigned board_buttons(void)
{
    return (pin_get(BUTTON_1) ? 0u : 1u) | (pin_get(BUTTON_2) ? 0u : 2u) | (pin_get(BUTTON_3) ? 0u : 4u);
}

/* ---- screen ---- */

void board_screen_light(bool on) { pin_set(SCREEN_LIGHT, on); }

bool board_screen(const uint8_t *message, int n)
{
    static bool busy;
    if (busy) {
        if (!(SCREEN_DMA->CSR & DMA_CSR_TCF) || !(USART10->ISR & USART_ISR_TC))
            return false;
        delay_ns(2000);        /* the screen wants 1 us before CS falls */
        pin_set(SCREEN_CS, false);
        pin_set(SCREEN_DISP, true); /* its memory holds a picture now */
        busy = false;
    }
    if (!message)
        return true;
    SCB_CleanDCache_by_Addr((void *)(uintptr_t)message, n);
    dma_stop(SCREEN_DMA);
    SCREEN_DMA->CTR1 = DMA_CTR1_SINC | DMA_CTR1_SSEC | DMA_CTR1_DSEC;
    SCREEN_DMA->CTR2 = HPDMA1_REQUEST_USART10_TX << DMA_CTR2_REQSEL_Pos | DMA_CTR2_DREQ;
    SCREEN_DMA->CBR1 = (uint32_t)n;
    SCREEN_DMA->CSAR = (uint32_t)(uintptr_t)message;
    SCREEN_DMA->CDAR = (uint32_t)(uintptr_t)&USART10->TDR;
    SCREEN_DMA->CLLR = 0;
    pin_set(SCREEN_CS, true);
    delay_ns(6000);            /* and 6 us after it rises */
    USART10->ICR = USART_ICR_TCCF;
    SCREEN_DMA->CCR = DMA_CCR_EN;
    busy = true;
    return true;
}
