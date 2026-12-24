/* The memory card, on four data lines, for FatFs (diskio.h) */
#include "board.h"
#include "pins.h"
#include "sdcard.h"
#include "ff.h"
#include "diskio.h"
#include <string.h>

enum { BLOCK_BYTES = 512, AT_ONCE = 32, BUSY_MS = 500 }; /* the SD standard allows 250 ms, slow cards take more */

static SD_HandleTypeDef card = {.Instance = SDMMC2};
static bool ready;
/* The card's own DMA works on whole lines of the processor's cache */
static uint8_t between[AT_ONCE * BLOCK_BYTES] __attribute__((aligned(32)));

void SDMMC2_IRQHandler(void) { HAL_SD_IRQHandler(&card); }

static void part_start(void)
{
    static const RIMC_MasterConfig_t us = {.MasterCID = RIF_CID_1, .SecPriv = RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV};
    __HAL_RCC_SDMMC2_CLK_ENABLE();
    __HAL_RCC_SDMMC2_FORCE_RESET();
    __HAL_RCC_SDMMC2_RELEASE_RESET();
    HAL_RIF_RIMC_ConfigMasterAttributes(RIF_MASTER_INDEX_SDMMC2, &us);
    HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_SDMMC2, RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV);
    pin_mode(SD_D0, PIN_PART, GPIO_AF11_SDMMC2, PULL_UP);
    pin_mode(SD_D1, PIN_PART, GPIO_AF11_SDMMC2, PULL_UP);
    pin_mode(SD_D2, PIN_PART, GPIO_AF11_SDMMC2, PULL_UP);
    pin_mode(SD_D3, PIN_PART, GPIO_AF11_SDMMC2, PULL_UP);
    pin_mode(SD_CMD, PIN_PART, GPIO_AF11_SDMMC2, PULL_UP);
    pin_mode(SD_CLK, PIN_PART, GPIO_AF11_SDMMC2, PULL_NONE);
    NVIC_SetPriority(SDMMC2_IRQn, URGENT_LINES);
    NVIC_EnableIRQ(SDMMC2_IRQn);
}

static bool wait_card(void)
{
    uint32_t from = HAL_GetTick();
    while (HAL_SD_GetCardState(&card) != HAL_SD_CARD_TRANSFER) {
        if (HAL_GetTick() - from > BUSY_MS)
            return ready = false;
        card_wait();
    }
    return true;
}

static bool wait_transfer(void)
{
    uint32_t from = HAL_GetTick();
    while (HAL_SD_GetState(&card) == HAL_SD_STATE_BUSY) {
        if (HAL_GetTick() - from > BUSY_MS) {
            HAL_SD_Abort(&card);
            return ready = false;
        }
        card_wait();
    }
    if (card.ErrorCode != HAL_SD_ERROR_NONE)
        ready = false;
    return ready;
}

DSTATUS disk_status(BYTE d)
{
    (void)d;
    return ready ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE d)
{
    (void)d;
    ready = false;
    part_start();
    card.State = HAL_SD_STATE_RESET;
    card.Init.ClockEdge = SDMMC_CLOCK_EDGE_RISING;
    card.Init.ClockPowerSave = SDMMC_CLOCK_POWER_SAVE_DISABLE;
    card.Init.BusWide = SDMMC_BUS_WIDE_4B;
    card.Init.HardwareFlowControl = SDMMC_HARDWARE_FLOW_CONTROL_ENABLE;
    card.Init.ClockDiv = 2;    /* 100 MHz / 4 = 25 MHz, which every card can do */
    if (HAL_SD_Init(&card) == HAL_OK) {
        ready = true;
        wait_card();
    }
    return disk_status(0);
}

DRESULT disk_read(BYTE d, BYTE *to, LBA_t at, UINT n)
{
    (void)d;
    while (n && ready) {
        UINT k = n < AT_ONCE ? n : AT_ONCE;
        /* nothing of it may be written back on top of the card's data */
        SCB_CleanInvalidateDCache_by_Addr(between, (int32_t)(k * BLOCK_BYTES));
        if (HAL_SD_ReadBlocks_DMA(&card, between, (uint32_t)at, k) != HAL_OK) {
            ready = false;
            break;
        }
        if (!wait_transfer() || !wait_card())
            break;
        SCB_InvalidateDCache_by_Addr(between, (int32_t)(k * BLOCK_BYTES));
        memcpy(to, between, k * BLOCK_BYTES);
        to += k * BLOCK_BYTES;
        at += k;
        n -= k;
    }
    return n ? RES_ERROR : RES_OK;
}

DRESULT disk_write(BYTE d, const BYTE *from, LBA_t at, UINT n)
{
    (void)d;
    while (n && ready) {
        UINT k = n < AT_ONCE ? n : AT_ONCE;
        memcpy(between, from, k * BLOCK_BYTES);
        SCB_CleanDCache_by_Addr(between, (int32_t)(k * BLOCK_BYTES));
        if (HAL_SD_WriteBlocks_DMA(&card, between, (uint32_t)at, k) != HAL_OK) {
            ready = false;
            break;
        }
        if (!wait_transfer() || !wait_card())
            break;
        from += k * BLOCK_BYTES;
        at += k;
        n -= k;
    }
    return n ? RES_ERROR : RES_OK;
}

DRESULT disk_ioctl(BYTE d, BYTE what, void *to)
{
    (void)d;
    if (!ready)
        return RES_NOTRDY;
    if (what == GET_SECTOR_COUNT)
        *(LBA_t *)to = card.SdCard.LogBlockNbr;
    else if (what == GET_BLOCK_SIZE)
        *(DWORD *)to = 1;
    return RES_OK;             /* CTRL_SYNC: every write has waited already */
}
