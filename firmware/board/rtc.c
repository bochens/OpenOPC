/* The battery-backed clock inside the STM32G474. Shared with Micro. */
#include "clock.h"
#include "board_api.h"
#include "stm32g4xx.h"

/* The clock and its crystal keep running on the battery while the power is
 * off. So this starts them only if they stand still. The crystal can take 2 s
 * to start; nothing waits for it. Without one, reading and setting fail. */
void board_clock_start(void)
{
    /* The chip must never charge the battery. Light's CR1220 may burst, and
     * Micro's board charges its cell by itself. */
    PWR->CR4 &= ~PWR_CR4_VBE;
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
    uint32_t t = DWT->CYCCNT;
    bool ok;
    while (!(ok = RTC->ICSR & RTC_ICSR_INITF) && DWT->CYCCNT - t < 170000) /* 1 ms */
        ;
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
