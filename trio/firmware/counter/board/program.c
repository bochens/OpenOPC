/* Copies the program to the flash chip U34 (W25Q128JV, 16 MB).
 *
 * The boot ROM put the program into the memory together with its header, from
 * USB or from this same chip. So the copy starts from what runs now, and no
 * other program is needed to write the chip. One data line and 15 MHz are fast
 * enough. */
#include "board.h"
#include "counter_board.h"
#include "card_io.h"
#include "pins.h"
#include <string.h>

#define PLACE 0x34180000u      /* the header, then the program */
#define SIZE 0x80000u          /* all that the boot ROM can load */
#define HEADER 0x324D5453u     /* "STM2" */
#define PAGE 256u
#define SECTOR 0x10000u

enum { WRITE_ENABLE = 0x06, STATUS = 0x05, READ = 0x0B, PROGRAM = 0x02, ERASE = 0xD8, NAME = 0x9F };
enum { NO_DATA, TO_CHIP, FROM_CHIP };

/* One command. at < 0: without an address. Data in whole bytes. */
static bool xspi(uint8_t what, int32_t at, int way, uint8_t *d, uint32_t n)
{
    uint32_t begun = HAL_GetTick();
    XSPI2->FCR = XSPI_FCR_CTEF | XSPI_FCR_CTCF;
    XSPI2->CR = XSPI_CR_EN | (way == FROM_CHIP ? 1u << XSPI_CR_FMODE_Pos : 0);
    if (n)
        XSPI2->DLR = n - 1;
    XSPI2->TCR = XSPI_TCR_SSHIFT | (what == READ ? 8u : 0); /* reads wait 8 clocks */
    XSPI2->CCR = 1u << XSPI_CCR_IMODE_Pos | (at < 0 ? 0 : 1u << XSPI_CCR_ADMODE_Pos | 2u << XSPI_CCR_ADSIZE_Pos) |
                 (n ? 1u << XSPI_CCR_DMODE_Pos : 0);
    XSPI2->IR = what;          /* starts it, unless an address follows */
    if (at >= 0)
        XSPI2->AR = (uint32_t)at;
    for (uint32_t i = 0; i < n;) {
        uint32_t s = XSPI2->SR;
        if (s & XSPI_SR_TEF || HAL_GetTick() - begun > 50)
            return false;
        if (way == TO_CHIP ? s & XSPI_SR_FTF : (s & XSPI_SR_FLEVEL) != 0) {
            volatile uint8_t *port = (volatile uint8_t *)&XSPI2->DR;
            if (way == TO_CHIP)
                *port = d[i++];
            else
                d[i++] = *port;
        }
    }
    while (!(XSPI2->SR & XSPI_SR_TCF) || XSPI2->SR & XSPI_SR_BUSY)
        if (HAL_GetTick() - begun > 50)
            return false;
    return true;
}

/* Erase or write, then wait until the chip has done it */
static bool change(uint8_t what, uint32_t at, uint8_t *d, uint32_t n)
{
    uint8_t status = 0;
    uint32_t begun = HAL_GetTick();
    if (!xspi(WRITE_ENABLE, -1, NO_DATA, NULL, 0) || !xspi(what, (int32_t)at, n ? TO_CHIP : NO_DATA, d, n))
        return false;
    do {
        watchdog_feed();
        card_wait();
        if (HAL_GetTick() - begun > 3000 || !xspi(STATUS, -1, FROM_CHIP, &status, 1))
            return false;
    } while (status & 1);
    return true;
}

static void start(void)
{
    RCC->AHB4ENSR = RCC_AHB4ENSR_GPIONENS;
    RCC->AHB5ENSR = RCC_AHB5ENSR_XSPI2ENS | RCC_AHB5ENSR_XSPIMENS;
    (void)RCC->AHB5ENR;
    RCC->AHB5RSTSR = RCC_AHB5RSTSR_XSPIMRSTS | RCC_AHB5RSTSR_XSPI2RSTS;
    RCC->AHB5RSTCR = RCC_AHB5RSTCR_XSPIMRSTC | RCC_AHB5RSTCR_XSPI2RSTC;
    RCC->CCIPR6 &= ~RCC_CCIPR6_XSPI2SEL; /* the bus clock */
    pin_set(PROGRAM_IO2, true);
    pin_set(PROGRAM_IO3, true);
    pin_mode(PROGRAM_IO2, PIN_OUT, 0, PULL_NONE);
    pin_mode(PROGRAM_IO3, PIN_OUT, 0, PULL_NONE);
    pin_mode(PROGRAM_CS, PIN_PART, GPIO_AF9_XSPIM_P2, PULL_UP);
    pin_mode(PROGRAM_IO0, PIN_PART, GPIO_AF9_XSPIM_P2, PULL_NONE);
    pin_mode(PROGRAM_IO1, PIN_PART, GPIO_AF9_XSPIM_P2, PULL_NONE);
    pin_mode(PROGRAM_CLK, PIN_PART, GPIO_AF9_XSPIM_P2, PULL_NONE);
    XSPI2->DCR1 = 23u << XSPI_DCR1_DEVSIZE_Pos | 7u << XSPI_DCR1_CSHT_Pos; /* 2^24 bytes */
    XSPI2->DCR2 = BUS_HZ / 15000000u - 1;
    while (XSPI2->SR & XSPI_SR_BUSY)
        ;
}

const char *board_store_program(void)
{
    const uint8_t *from = (const uint8_t *)PLACE;
    uint8_t d[PAGE];
    if (*(const uint32_t *)PLACE != HEADER)
        return "not stored: this program was not loaded with its header";
    start();
    if (!xspi(NAME, -1, FROM_CHIP, d, 3) || d[0] != 0xEF || d[2] != 0x18)
        return "not stored: the flash chip does not answer";
    /* The header goes in last. Cut off halfway, the instrument does not start
     * a broken program: load it again over USB. */
    for (uint32_t at = 0; at < SIZE; at += SECTOR)
        if (!change(ERASE, at, NULL, 0))
            return "not stored: the flash chip can't be erased";
    for (uint32_t at = SIZE; at;) {
        at -= PAGE;
        memcpy(d, from + at, PAGE);
        if (!change(PROGRAM, at, d, PAGE))
            return "not stored: the flash chip can't be written";
    }
    for (uint32_t at = 0; at < SIZE; at += PAGE) {
        if (!xspi(READ, (int32_t)at, FROM_CHIP, d, PAGE) || memcmp(d, from + at, PAGE))
            return "stored wrongly: load the program over USB again";
        watchdog_feed();
        card_wait();
    }
    return NULL;
}
