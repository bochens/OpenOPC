/* A USB serial port, made with TinyUSB. The start of the USB part follows
 * TinyUSB's own code for ST's boards. */
#include "counter.h"
#include "counter_board.h"
#include "board.h"
#include "tusb.h"
#include <string.h>

void USB1_OTG_HS_IRQHandler(void) { tud_int_handler(0); }
uint32_t tusb_time_millis_api(void) { return board_ms(); }

void usb_start(void)
{
    HAL_PWREx_EnableVddUSBVMEN();
    for (uint32_t from = board_ms(); !__HAL_PWR_GET_FLAG(PWR_FLAG_USB33RDY) && board_ms() - from < 100;)
        ;
    HAL_PWREx_EnableVddUSB();
    HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_OTG1HS, RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV);

    __HAL_RCC_USB1_OTG_HS_FORCE_RESET();
    __HAL_RCC_USB1_OTG_HS_PHY_FORCE_RESET();
    LL_AHB5_GRP1_ForceReset(RCC_AHB5RSTSR_OTG1PHYCTLRSTS);
    RCC_PeriphCLKInitTypeDef p = {0};
    p.PeriphClockSelection = RCC_PERIPHCLK_USBOTGHS1;
    p.UsbOtgHs1ClockSelection = RCC_USBOTGHS1CLKSOURCE_HSE_DIRECT; /* the crystal's 24 MHz */
    HAL_RCCEx_PeriphCLKConfig(&p);
    LL_AHB5_GRP1_ReleaseReset(RCC_AHB5RSTSR_OTG1PHYCTLRSTS);
    __HAL_RCC_USB1_OTG_HS_CLK_ENABLE();
    delay_ns(1000);
    USB1_HS_PHYC->USBPHYC_CR = (USB1_HS_PHYC->USBPHYC_CR & ~USB_USBPHYC_CR_FSEL) | USB_USBPHYC_CR_FSEL_1 /* 24 MHz */;
    __HAL_RCC_USB1_OTG_HS_PHY_RELEASE_RESET();
    delay_ns(1000);
    __HAL_RCC_USB1_OTG_HS_RELEASE_RESET();
    __HAL_RCC_USB1_OTG_HS_PHY_CLK_ENABLE();
    tusb_init();
    NVIC_SetPriority(USB1_OTG_HS_IRQn, URGENT_USB);
}

void usb_poll(void) { tud_task(); }

void board_receive(void)
{
    usb_poll();
    if (lines_joined())
        lines_join();
    while (!lines_joined() && tud_cdc_available())
        counter_host_byte((char)tud_cdc_read_char());
    lines_poll();
}

/* For loading the radio: bytes as they are */
int usb_read(uint8_t *to, int most) { return (int)tud_cdc_read(to, (uint32_t)most); }

int usb_write(const uint8_t *d, int n)
{
    n = (int)tud_cdc_write(d, (uint32_t)n);
    tud_cdc_write_flush();
    return n;
}

bool board_write(const char *text, int len)
{
    if (lines_joined() || !tud_cdc_connected() || tud_cdc_write_available() < (uint32_t)len)
        return false;
    tud_cdc_write(text, (uint32_t)len);
    tud_cdc_write_flush();
    return true;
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
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CONFIG_LEN, TUSB_DESC_CONFIG_ATT_SELF_POWERED, 100),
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
        t = "OpenOPC Trio";
    } else if (index == 3) {
        for (int i = 0; i < 24; i++) {
            uint32_t word = ((const volatile uint32_t *)UID_BASE)[i / 8];
            serial[i] = "0123456789ABCDEF"[word >> (28 - i % 8 * 4) & 15];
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
