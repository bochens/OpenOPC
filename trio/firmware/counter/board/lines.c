/* Two serial lines: the control processor, and the radio */
#include "counter.h"
#include "counter_board.h"
#include "board.h"
#include "pins.h"

#define LINK_BAUD 1000000u
#define RADIO_BAUD 460800u
#define IN 4096u               /* 40 ms of the faster line. Powers of two */
#define OUT 16384u

typedef struct {
    USART_TypeDef *u;
    volatile uint32_t in_put, in_get, out_put, out_get;
    uint8_t in[IN], out[OUT];
} line_t;
static line_t control = {.u = USART3}, radio = {.u = UART7};
static bool radio_on;

static void start(line_t *l, uint32_t baud, IRQn_Type irq)
{
    l->u->CR1 = 0;
    l->u->BRR = (BUS_HZ + baud / 2) / baud;
    l->u->CR1 = USART_CR1_FIFOEN | USART_CR1_RE | USART_CR1_TE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;
    NVIC_SetPriority(irq, URGENT_LINES);
    NVIC_EnableIRQ(irq);
}

static void interrupt(line_t *l)
{
    USART_TypeDef *u = l->u;
    u->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF; /* a spoiled packet fails its checksum */
    while (u->ISR & USART_ISR_RXNE_RXFNE) {
        uint8_t b = (uint8_t)u->RDR;
        if (l->in_put - l->in_get < IN)
            l->in[l->in_put++ % IN] = b;
    }
    while (l->out_put != l->out_get && u->ISR & USART_ISR_TXE_TXFNF)
        u->TDR = l->out[l->out_get++ % OUT];
    if (l->out_put == l->out_get)
        u->CR1 &= ~USART_CR1_TXEIE_TXFNFIE;
}

void USART3_IRQHandler(void) { interrupt(&control); }
void UART7_IRQHandler(void) { interrupt(&radio); }

/* All or nothing */
static bool send(line_t *l, IRQn_Type irq, const uint8_t *d, uint32_t n)
{
    if (OUT - (l->out_put - l->out_get) < n)
        return false;
    for (uint32_t i = 0; i < n; i++)
        l->out[(l->out_put + i) % OUT] = d[i];
    NVIC_DisableIRQ(irq);      /* it changes CR1 too */
    __DSB();
    __ISB();
    l->out_put += n;
    l->u->CR1 |= USART_CR1_TXEIE_TXFNFIE;
    NVIC_EnableIRQ(irq);
    return true;
}

void lines_start(void)
{
    RCC->APB1ENSR1 = RCC_APB1ENSR1_USART3ENS | RCC_APB1ENSR1_UART7ENS;
    (void)RCC->APB1ENR1;
    start(&control, LINK_BAUD, USART3_IRQn);
    pin_mode(LINK_TX, PIN_PART, GPIO_AF7_USART3, PULL_NONE);
    pin_mode(LINK_RX, PIN_PART, GPIO_AF7_USART3, PULL_UP);
    pin_set(RF_ON, false);
    pin_mode(RF_ON, PIN_OUT, 0, PULL_NONE);
}

void lines_poll(void)
{
    while (control.in_get != control.in_put) {
        uint8_t b = control.in[control.in_get % IN];
        control.in_get++;
        counter_link_byte(b);
    }
    while (radio.in_get != radio.in_put) {
        char b = (char)radio.in[radio.in_get % IN];
        radio.in_get++;
        counter_radio_byte(b);
    }
}

bool board_send(const uint8_t *packet, int n) { return send(&control, USART3_IRQn, packet, (uint32_t)n); }

/* The radio's own loader finds out the speed by itself. 115200 bit/s is what
 * esptool begins with. */
void board_radio_load(void)
{
    uint8_t b[64];
    board_radio_power(false);
    HAL_Delay(200);            /* its supply runs empty */
    pin_set(RF_BOOT, false);
    pin_mode(RF_BOOT, PIN_OUT, 0, PULL_NONE);
    radio_on = true;
    pin_mode(RF_TX, PIN_PART, GPIO_AF8_UART7, PULL_NONE);
    pin_mode(RF_RX, PIN_PART, GPIO_AF8_UART7, PULL_UP);
    pin_set(RF_ON, true);
    start(&radio, 115200, UART7_IRQn);
    for (uint32_t last = HAL_GetTick(); HAL_GetTick() - last < 20000;) {
        watchdog_feed();
        usb_poll();
        int n = usb_read(b, board_radio_room() < (int)sizeof b ? 0 : (int)sizeof b);
        if (n) {
            last = HAL_GetTick();
            send(&radio, UART7_IRQn, b, (uint32_t)n);
        }
        for (n = 0; n < (int)sizeof b && radio.in_get != radio.in_put; n++)
            b[n] = radio.in[radio.in_get++ % IN];
        for (int sent = 0; sent < n && HAL_GetTick() - last < 20000;) {
            sent += usb_write(b + sent, n - sent);
            usb_poll();
            watchdog_feed();
        }
    }
    board_radio_power(false);
    NVIC_SystemReset();
}

/* While the radio has no power, no pin may feed it: its lines are inputs. */
void board_radio_power(bool on)
{
    if (on == radio_on)
        return;
    radio_on = on;
    if (on) {
        pin_set(RF_ON, true);
        pin_mode(RF_BOOT, PIN_IN, 0, PULL_UP);
        pin_mode(RF_TX, PIN_PART, GPIO_AF8_UART7, PULL_NONE);
        pin_mode(RF_RX, PIN_PART, GPIO_AF8_UART7, PULL_UP);
        start(&radio, RADIO_BAUD, UART7_IRQn);
    } else {
        NVIC_DisableIRQ(UART7_IRQn);
        UART7->CR1 = 0;
        radio.in_get = radio.in_put = radio.out_get = radio.out_put = 0;
        pin_mode(RF_TX, PIN_IN, 0, PULL_NONE);
        pin_mode(RF_RX, PIN_IN, 0, PULL_NONE);
        pin_mode(RF_BOOT, PIN_IN, 0, PULL_NONE);
        pin_set(RF_ON, false);
    }
}

int board_radio_room(void) { return radio_on ? (int)(OUT - (radio.out_put - radio.out_get)) : 0; }

void board_radio_write(const char *text, int n)
{
    if (radio_on)
        send(&radio, UART7_IRQn, (const uint8_t *)text, (uint32_t)n);
}
