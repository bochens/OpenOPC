#include "card.h"
#include "clock.h"
#include "board_api.h"
#include "ff.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE 8192u           /* a power of two */
#define RETRY_MS 10000u
#define WRITE_MS 2000u        /* shorter text waits this long at most */
#define SPARE_MS 10000u       /* card_spare(true): time between two writes */
#define SYNC_MS 10000u        /* a power cut loses no more than this */

static struct {
    card_state_t state;
    uint32_t in, out, tried_ms, wrote_ms, synced_ms;
    bool tried, unsynced, spare, more;
    int number;
    FATFS fs;
    FIL file;
    char queue[QUEUE];
} c;

void card_init(void) { memset(&c, 0, sizeof c); }
void card_spare(bool on) { c.spare = on; }
card_state_t card_state(void) { return c.state; }
int card_file_number(void) { return c.number; }

const char *card_state_text(card_state_t s)
{
    static const char *const t[] = {"none", "ready", "stopped working", "full"};
    return t[s];
}

#if !FF_FS_NORTC
/* For FatFs: the date of a file, UTC */
DWORD get_fattime(void)
{
    uint32_t t = clock_now();
    date_t d = date_from_unix(t ? t : 1767225600u); /* not set: 1 January 2026 */
    return (DWORD)(d.year - 1980) << 25 | (DWORD)d.month << 21 | (DWORD)d.day << 16 |
           (DWORD)d.hour << 11 | (DWORD)d.minute << 5 | (DWORD)d.second / 2;
}
#endif

bool card_queue(const char *text, int len)
{
    if (c.state != CARD_READY || QUEUE - (c.in - c.out) < (uint32_t)len)
        return false;
    for (int i = 0; i < len; i++)
        c.queue[c.in++ % QUEUE] = text[i];
    return true;
}

/* The number after the highest one on the card */
static int next_number(void)
{
    DIR dir;
    FILINFO info;
    int highest = 0, n;
    if (f_opendir(&dir, "") != FR_OK)
        return -1;
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0])
        if (!strncmp(info.fname, "OPC", 3) && (n = atoi(info.fname + 3)) > highest)
            highest = n;
    f_closedir(&dir);
    return highest + 1;
}

static void look_for_card(void)
{
    char name[16];
    c.tried = true;
    c.tried_ms = board_ms();
    if (f_mount(&c.fs, "", 1) != FR_OK)
        return;
    int n = next_number();
    if (n < 1 || n > 99999)
        return;
    snprintf(name, sizeof name, "OPC%05d.TXT", n);
    if (f_open(&c.file, name, FA_WRITE | FA_CREATE_NEW) != FR_OK)
        return;
    c.number = n;
    c.in = c.out = 0;
    c.unsynced = true;
    c.wrote_ms = c.synced_ms = board_ms();
    c.state = CARD_READY;
}

static void stop(card_state_t why)
{
    if (why == CARD_FULL)
        f_close(&c.file);
    f_mount(NULL, "", 0);
    c.state = why;
    c.tried_ms = board_ms();
}

/* Write what is waiting, up to the end of the ring. */
static void write_out(void)
{
    UINT done = 0;
    uint32_t at = c.out % QUEUE, n = c.in - c.out;
    if (n > QUEUE - at)
        n = QUEUE - at;
    FRESULT r = f_write(&c.file, c.queue + at, n, &done);
    c.out += done;
    c.wrote_ms = board_ms();
    c.unsynced = true;
    if (r != FR_OK || done < n)
        stop(r != FR_OK ? CARD_FAULT : CARD_FULL);
}

void card_flush(void)
{
    for (int i = 0; i < 4 && c.state == CARD_READY && c.in != c.out; i++)
        write_out();
    if (c.state == CARD_READY && f_sync(&c.file) != FR_OK)
        stop(CARD_FAULT);
}

void card_poll(void)
{
    uint32_t now = board_ms();
    if (c.state == CARD_NONE || c.state == CARD_FAULT) {
        if (!c.tried || now - c.tried_ms >= RETRY_MS)
            look_for_card();
        return;
    }
    if (c.state != CARD_READY)
        return;
    uint32_t n = c.in - c.out;
    bool due = c.spare ? now - c.wrote_ms >= SPARE_MS || n >= QUEUE / 4 * 3 : n >= 512 || now - c.wrote_ms >= WRITE_MS;
    if (n && (due || c.more)) {
        write_out();
        c.more = c.spare && c.out != c.in; /* the rest, from the start of the queue */
        if (c.state != CARD_READY)
            return;
    }
    if (c.unsynced && (c.spare ? !c.more : now - c.synced_ms >= SYNC_MS)) {
        c.synced_ms = now;
        c.unsynced = false;
        if (f_sync(&c.file) != FR_OK)
            stop(CARD_FAULT);
    }
}
