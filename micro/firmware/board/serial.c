/* The ways out: serial lines on the host plug at 115200 baud, a USB serial port
 * made with TinyUSB, and the memory card. */
#include "board.h"
#include "card.h"
#include "instrument.h"
#include "tusb.h"
#include <string.h>

#define BAUD 115200u
#define TX_SIZE 8192u /* powers of two */
#define RX_SIZE 128u

static uint8_t tx[TX_SIZE], rx[RX_SIZE];
static volatile uint32_t tx_in, tx_out, rx_in, rx_out;
static int ports = PORT_ALL;

/* ---- serial lines ---- */

static void uart_start(void)
{
    USART3->CR1 = 0;
    USART3->CR2 = 0;
    USART3->CR3 = USART_CR3_OVRDIS;
    USART3->BRR = (170000000u + BAUD / 2) / BAUD;
    USART3->CR1 = USART_CR1_FIFOEN | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE |
                  USART_CR1_UE;
    NVIC_SetPriority(USART3_IRQn, 9);
    NVIC_EnableIRQ(USART3_IRQn);
}

void USART3_IRQHandler(void)
{
    USART3->ICR = USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF | USART_ICR_ORECF;
    while (USART3->ISR & USART_ISR_RXNE_RXFNE) {
        uint8_t c = (uint8_t)USART3->RDR;
        if (rx_in - rx_out < RX_SIZE)
            rx[rx_in++ % RX_SIZE] = c;
    }
    while (tx_out != tx_in && USART3->ISR & USART_ISR_TXE_TXFNF)
        USART3->TDR = tx[tx_out++ % TX_SIZE];
    if (tx_out == tx_in)
        USART3->CR1 &= ~USART_CR1_TXEIE_TXFNFIE;
}

static int uart_room(void) { return (int)(TX_SIZE - (tx_in - tx_out)); }

static void uart_write(const char *text, int len)
{
    uint32_t in = tx_in;
    for (int i = 0; i < len; i++)
        tx[in++ % TX_SIZE] = (uint8_t)text[i];
    __DMB();
    tx_in = in;
    uint32_t key = board_lock();
    USART3->CR1 |= USART_CR1_TXEIE_TXFNFIE;
    board_unlock(key);
}

/* ---- all ports ---- */

void USB_HP_IRQHandler(void) { tud_int_handler(0); }
void USB_LP_IRQHandler(void) { tud_int_handler(0); }
void USBWakeUp_IRQHandler(void) { tud_int_handler(0); }
uint32_t tusb_time_millis_api(void) { return board_ms(); }

void serial_start(void)
{
    uart_start();
    tusb_init();
    NVIC_SetPriority(USB_HP_IRQn, 8);
    NVIC_SetPriority(USB_LP_IRQn, 8);
    NVIC_SetPriority(USBWakeUp_IRQn, 8);
}

void serial_poll(void) { tud_task(); }

void board_port(int p) { ports = p; }

static bool usb_listens(void) { return ports & PORT_USB && tud_cdc_connected(); }

int board_write_room(void)
{
    int usb = usb_listens() ? (int)tud_cdc_write_available() : -1;
    if (!(ports & PORT_SERIAL)) /* nobody can tell if somebody listens there */
        return usb;
    int uart = uart_room();
    return usb >= 0 && usb < uart ? usb : uart;
}

bool board_write(const char *text, int len)
{
    bool sent = false, missed = false;
    if (ports & PORT_SERIAL) {
        if (uart_room() >= len) {
            uart_write(text, len);
            sent = true;
        } else {
            missed = true;
        }
    }
    if (usb_listens()) {
        if (tud_cdc_write_available() >= (uint32_t)len) {
            tud_cdc_write(text, (uint32_t)len);
            tud_cdc_write_flush();
            sent = true;
        } else {
            missed = true;
        }
    }
    if (ports & PORT_CARD)
        sent |= card_queue(text, len);
    return sent && !missed;
}

typedef struct { char text[COMMAND_MAX]; uint32_t n; bool too_long; } line_t;

/* Returns the line when c ends it. */
static char *line_add(line_t *l, char c)
{
    if (c != '\n' && c != '\r') {
        if (l->n < sizeof l->text - 1)
            l->text[l->n++] = c;
        else
            l->too_long = true;
        return NULL;
    }
    bool use = l->n > 0 && !l->too_long; /* never act on half a command */
    l->text[l->n] = 0;
    l->n = 0;
    l->too_long = false;
    return use ? l->text : NULL;
}

char *serial_line(int *port)
{
    static line_t uart, usb;
    char *done;
    *port = PORT_SERIAL;
    while (rx_out != rx_in)
        if ((done = line_add(&uart, (char)rx[rx_out++ % RX_SIZE])))
            return done;
    *port = PORT_USB;
    while (tud_cdc_available())
        if ((done = line_add(&usb, (char)tud_cdc_read_char())))
            return done;
    return NULL;
}

/* ---- what the computer is told about this device ---- */

/* 1209:0001 is the pid.codes number for private testing. Ask pid.codes for a
 * number of our own before publishing hardware. */
static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x1209,
    .idProduct = 0x0001,
    .bcdDevice = 0x0001,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};
uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&device; }

#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CONFIG_LEN, 0, 500), /* asks for 500 mA */
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, 64),
};
uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return configuration;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t language)
{
    static uint16_t d[33];
    static const char *const names[] = {NULL, "OpenOPC", "OpenOPC Micro"};
    char serial[25];
    const char *t = names[index < 3 ? index : 0];
    (void)language;
    if (index == 0) {
        d[0] = TUSB_DESC_STRING << 8 | 4;
        d[1] = 0x0409; /* English */
        return d;
    }
    if (index == 3) {
        const uint8_t *id = (const uint8_t *)UID_BASE;
        for (int i = 0; i < 12; i++) {
            serial[2 * i] = "0123456789ABCDEF"[id[i] >> 4];
            serial[2 * i + 1] = "0123456789ABCDEF"[id[i] & 15];
        }
        serial[24] = 0;
        t = serial;
    }
    if (!t)
        return NULL;
    size_t n = strlen(t);
    for (size_t i = 0; i < n; i++)
        d[i + 1] = (uint8_t)t[i];
    d[0] = (uint16_t)(TUSB_DESC_STRING << 8 | (2 * n + 2));
    return d;
}
