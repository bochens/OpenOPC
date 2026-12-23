#include "sdcard.h"
#include "board_api.h"
#include "ff.h"
#include "diskio.h"

#define START_MS 1000u
#define READ_MS 200u
#define WRITE_MS 500u
#define TOKEN 0xFE            /* comes before a block of data */
#define IDLE 0x01             /* answers to a command */
#define NO_ANSWER 0xFF

static bool ready, by_block;  /* by_block: larger than 2 GB, counts in blocks */

static void release(void)
{
    bus_select(false);
    bus_byte(0xFF); /* the card lets go of its output after 8 more clocks */
}

/* Wait until the card sends something else than its busy signal. */
static bool idle(uint32_t limit_ms)
{
    uint32_t start = board_ms();
    while (bus_byte(0xFF) != 0xFF) {
        if (board_ms() - start > limit_ms)
            return false;
        card_wait();
    }
    return true;
}

static uint8_t crc7(const uint8_t *b, int n)
{
    uint8_t crc = 0;
    while (n--) {
        uint8_t v = *b++;
        for (int k = 0; k < 8; k++, v = (uint8_t)(v << 1))
            crc = (uint8_t)((crc << 1) ^ (((crc << 1) ^ v) & 0x80 ? 0x89 : 0)) & 0xFF;
    }
    return crc & 0x7F;
}

static uint16_t crc16(const uint8_t *b, int n)
{
    uint32_t crc = 0;
    while (n--) {
        crc = (crc >> 8 | crc << 8) & 0xFFFF;
        crc ^= *b++;
        crc ^= (crc & 0xFF) >> 4;
        crc ^= crc << 12 & 0xFFFF;
        crc ^= (crc & 0xFF) << 5;
    }
    return (uint16_t)crc;
}

/* Send a command and return the first byte of the answer. The card stays
 * selected. */
static uint8_t command(int number, uint32_t value)
{
    uint8_t b[6] = {(uint8_t)(0x40 | number), (uint8_t)(value >> 24), (uint8_t)(value >> 16),
                    (uint8_t)(value >> 8), (uint8_t)value, 0};
    b[5] = (uint8_t)(crc7(b, 5) << 1 | 1);
    release();
    bus_select(true);
    if (number != 0 && !idle(WRITE_MS))
        return NO_ANSWER;
    for (int i = 0; i < 6; i++)
        bus_byte(b[i]);
    uint8_t r = NO_ANSWER;
    for (int i = 0; i < 10 && r & 0x80; i++)
        r = bus_byte(0xFF);
    return r;
}

static uint32_t four_bytes(void)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++)
        v = v << 8 | bus_byte(0xFF);
    return v;
}

static bool start(void)
{
    bus_fast(false);
    bus_select(false);
    for (int i = 0; i < 10; i++) /* it wants 74 clocks or more first */
        bus_byte(0xFF);
    uint8_t r = NO_ANSWER;
    for (int i = 0; i < 10 && r != IDLE; i++)
        r = command(0, 0);
    if (r != IDLE)
        return false;
    /* Cards of the first generation don't know command 8. */
    bool version2 = command(8, 0x1AA) == IDLE;
    if (version2 && (four_bytes() & 0xFFF) != 0x1AA)
        return false;
    uint32_t begin = board_ms();
    do {
        if (board_ms() - begin > START_MS)
            return false;
        card_wait();
        command(55, 0);
        r = command(41, version2 ? 1u << 30 : 0);
    } while (r == IDLE);
    if (r != 0)
        return false;
    by_block = false;
    if (version2) {
        if (command(58, 0) != 0)
            return false;
        by_block = four_bytes() >> 30 & 1;
    }
    if (!by_block && command(16, 512) != 0)
        return false;
    bus_fast(true);
    return true;
}

static bool read_block(uint8_t *to, uint32_t block)
{
    if (command(17, by_block ? block : block * 512) != 0)
        return false;
    uint32_t begin = board_ms();
    uint8_t c;
    while ((c = bus_byte(0xFF)) == 0xFF) {
        if (board_ms() - begin > READ_MS)
            return false;
        card_wait();
    }
    if (c != TOKEN)
        return false;
    for (int i = 0; i < 512; i++)
        to[i] = bus_byte(0xFF);
    uint16_t crc = (uint16_t)(bus_byte(0xFF) << 8);
    crc |= bus_byte(0xFF);
    return crc == crc16(to, 512);
}

static bool write_block(const uint8_t *from, uint32_t block)
{
    if (command(24, by_block ? block : block * 512) != 0)
        return false;
    uint16_t crc = crc16(from, 512);
    bus_byte(0xFF);
    bus_byte(TOKEN);
    for (int i = 0; i < 512; i++)
        bus_byte(from[i]);
    bus_byte((uint8_t)(crc >> 8));
    bus_byte((uint8_t)crc);
    if ((bus_byte(0xFF) & 0x1F) != 0x05)
        return false;
    if (!idle(WRITE_MS))
        return false;
    /* Command 13 tells whether the block really went into the memory. */
    return command(13, 0) == 0 && bus_byte(0xFF) == 0;
}

DSTATUS disk_status(BYTE drive) { return drive == 0 && ready ? 0 : STA_NOINIT; }

DSTATUS disk_initialize(BYTE drive)
{
    ready = drive == 0 && start();
    release();
    return disk_status(drive);
}

DRESULT disk_read(BYTE drive, BYTE *to, LBA_t block, UINT n)
{
    bool ok = drive == 0 && ready;
    for (; ok && n; n--, block++, to += 512) {
        ok = read_block(to, block) || read_block(to, block);
        card_wait();
    }
    release();
    return ok ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE drive, const BYTE *from, LBA_t block, UINT n)
{
    bool ok = drive == 0 && ready;
    for (; ok && n; n--, block++, from += 512) {
        ok = write_block(from, block) || write_block(from, block);
        card_wait();
    }
    release();
    return ok ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE drive, BYTE what, void *p)
{
    (void)p;
    if (drive != 0 || !ready)
        return RES_NOTRDY;
    if (what != CTRL_SYNC)
        return RES_PARERR;
    bus_select(true);
    bool ok = idle(WRITE_MS);
    release();
    return ok ? RES_OK : RES_ERROR;
}
