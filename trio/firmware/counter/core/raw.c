#include "raw.h"
#include "board_api.h"
#include "card.h"
#include "ff.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define ROOM (256u * 1024)     /* a power of two */
#define PIECE (16u * 1024)     /* written at once */
#define FILE_MOST (1u << 30)
#define KEEP_FREE (1u << 30)
#define SYNC_MS 10000u         /* a power cut loses no more than this */
#define ROUND 14               /* samples kept before the first and after the last signal */

static struct {
    uint32_t in, out, turn, kept, lost;
    int number, part;          /* of the open file, 0 = none */
    bool full;
    uint32_t size, synced_ms;
    FIL file;
    uint8_t room[ROOM];
} r;

_Static_assert(sizeof(raw_head_t) == 88, "the same on every computer");

void raw_init(void) { memset(&r, 0, sizeof r); }
uint32_t raw_kept(void) { return r.kept; }
uint32_t raw_lost(void) { return r.lost; }

static void put(const void *data, uint32_t n)
{
    const uint8_t *b = data;
    for (uint32_t i = 0; i < n; i++)
        r.room[r.in++ % ROOM] = b[i];
}

void raw_add(const particle *p, const finder *f, uint32_t one_in, uint32_t unix_s)
{
    if (!one_in || ++r.turn < one_in)
        return;
    r.turn = 0;
    if (card_state() != CARD_READY || r.full)
        return;
    uint64_t at = p->time >> 8;
    uint32_t before = (uint32_t)(p->flight[0] + p->flight[1]) + ROUND;
    if (before > RAW_MOST - ROUND)
        before = RAW_MOST - ROUND;
    uint32_t n = before + ROUND;
    raw_head_t h = {.mark = {'T', 'R', 'I', 'O'}, .version = 1, .unix_s = unix_s, .one_in = one_in,
        .time = p->time, .kind = (uint8_t)p->kind, .flags = (uint8_t)(p->clipped | p->rough << 1),
        .samples = (uint16_t)n, .violet_at = (uint16_t)before, .um = p->um, .optical_um = p->optical_um,
        .flight_um = p->flight_um, .misfit = p->misfit, .speed = f->speed,
        .flight = {p->flight[0], p->flight[1]}};
    h.bytes = (uint16_t)(sizeof h + n * sizeof(int16_t) * SENSORS);
    for (int c = 0; c < SENSORS; c++)
        h.level[c] = f->base[c];
    uint32_t start = r.in;
    if (at < before || ROOM - (r.in - r.out) < h.bytes) {
        r.lost++;
        return;
    }
    put(&h, sizeof h);
    for (uint64_t k = at - before; k < at - before + n; k++) {
        int16_t s[SENSORS];
        for (int c = 0; c < SENSORS; c++)
            s[c] = f->past[c][k & (HISTORY - 1)];
        put(s, sizeof s);
    }
    /* The converters go on writing. Were these samples still the old ones? */
    if (__atomic_load_n(&f->newest, __ATOMIC_ACQUIRE) - (uint32_t)(at - before) > HISTORY - 512) {
        r.in = start;
        r.lost++;
        return;
    }
    r.kept++;
}

float raw_free_gb(void)
{
    FATFS *fs;
    DWORD clusters;
    if (card_state() != CARD_READY || f_getfree("", &clusters, &fs) != FR_OK)
        return NAN;
    return (float)((double)clusters * fs->csize * 512 / 1e9);
}

static bool room_on_card(void)
{
    FATFS *fs;
    DWORD clusters;
    return f_getfree("", &clusters, &fs) == FR_OK &&
           (uint64_t)clusters * fs->csize * 512 > (uint64_t)KEEP_FREE + FILE_MOST;
}

static void next_file(void)
{
    char name[32];
    if (r.part)
        f_close(&r.file);
    r.size = 0;
    r.full = true; /* unless all goes well */
    if (r.part >= 99 || !room_on_card())
        return;
    r.part++;
    snprintf(name, sizeof name, "OPC%05d.R%02d", r.number, r.part);
    r.full = f_open(&r.file, name, FA_WRITE | FA_CREATE_NEW) != FR_OK;
}

static void write(uint32_t least)
{
    if (card_state() != CARD_READY) {
        r.number = r.part = 0;
        r.full = false;
        r.in = r.out = 0;
        return;
    }
    if (r.number != card_file_number()) { /* a card was put in */
        r.number = card_file_number();
        r.part = 0;
        r.full = false;
        r.in = r.out = 0;
    }
    uint32_t n = r.in - r.out, at = r.out % ROOM;
    if (n < least || !n || r.full)
        return;
    if (!r.part || r.size >= FILE_MOST)
        next_file();
    if (r.full)
        return;
    if (n > ROOM - at)
        n = ROOM - at;
    if (n > PIECE)
        n = PIECE;
    UINT done = 0;
    FRESULT e = f_write(&r.file, r.room + at, n, &done);
    r.out += done;
    r.size += done;
    if (e == FR_OK && done == n && board_ms() - r.synced_ms >= SYNC_MS) {
        r.synced_ms = board_ms();
        e = f_sync(&r.file);
    }
    if (e != FR_OK || done < n)
        r.full = true;
}

void raw_poll(void) { write(board_ms() - r.synced_ms >= SYNC_MS ? 1 : PIECE); }

void raw_flush(void)
{
    for (int i = 0; i < 20 && r.in != r.out && !r.full; i++)
        write(1);
    if (r.part && !r.full)
        f_sync(&r.file);
}
