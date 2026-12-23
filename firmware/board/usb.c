/* A USB serial port, made with TinyUSB. */
#include "board.h"
#include "instrument.h"
#include "tusb.h"
#include <string.h>

void USB_HP_IRQHandler(void) { tud_int_handler(0); }
void USB_LP_IRQHandler(void) { tud_int_handler(0); }
void USBWakeUp_IRQHandler(void) { tud_int_handler(0); }
uint32_t tusb_time_millis_api(void) { return board_ms(); }

void usb_start(void)
{
    tusb_init();
    NVIC_SetPriority(USB_HP_IRQn, 8);
    NVIC_SetPriority(USB_LP_IRQn, 8);
    NVIC_SetPriority(USBWakeUp_IRQn, 8);
}

void usb_poll(void) { tud_task(); }

char *usb_line(void)
{
    static char line[COMMAND_MAX];
    static uint32_t n;
    static bool too_long;
    while (tud_cdc_available()) {
        char c = (char)tud_cdc_read_char();
        if (c != '\n' && c != '\r') {
            if (n < sizeof line - 1)
                line[n++] = c;
            else
                too_long = true;
            continue;
        }
        bool use = n > 0 && !too_long; /* never act on half a command */
        line[n] = 0;
        n = 0;
        too_long = false;
        if (use)
            return line;
    }
    return NULL;
}

bool board_write(const char *text, int len)
{
    if (!tud_cdc_connected() || tud_cdc_write_available() < (uint32_t)len)
        return false;
    tud_cdc_write(text, (uint32_t)len);
    tud_cdc_write_flush();
    return true;
}

int board_write_room(void)
{
    return tud_cdc_connected() ? (int)tud_cdc_write_available() : -1;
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
    char serial[25];
    const char *t;
    (void)language;
    if (index == 0) {
        d[0] = TUSB_DESC_STRING << 8 | 4;
        d[1] = 0x0409; /* English */
        return d;
    }
    if (index == 1) {
        t = "OpenOPC";
    } else if (index == 2) {
        t = "OpenOPC particle counter";
    } else if (index == 3) {
        const uint8_t *id = (const uint8_t *)UID_BASE;
        for (int i = 0; i < 12; i++) {
            serial[2 * i] = "0123456789ABCDEF"[id[i] >> 4];
            serial[2 * i + 1] = "0123456789ABCDEF"[id[i] & 15];
        }
        serial[24] = 0;
        t = serial;
    } else {
        return NULL;
    }
    size_t n = strlen(t);
    for (size_t i = 0; i < n; i++)
        d[i + 1] = (uint8_t)t[i];
    d[0] = (uint16_t)(TUSB_DESC_STRING << 8 | (2 * n + 2));
    return d;
}
