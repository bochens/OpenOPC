#include "sim_card.h"
#include "board_api.h"
#include "sdcard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCKS 81920u
#define RESERVED 32u
#define FAT_BLOCKS 640u
#define DATA (RESERVED + 2 * FAT_BLOCKS)

sim_card_t sim_card;
static uint8_t disk[BLOCKS][512];
static uint32_t part; /* first block of the partition */

static bool selected, fast, awake, idle_state = true, app;
static uint8_t cmd[6], reply[600];
static int cmd_n, reply_n, reply_at, start_tries, clocks;
static int data_n = -1; /* bytes of a block being written, -1: none */
static uint8_t data[515];
static uint32_t write_to, busy_until;

/* ---- the format ---- */

static void put(uint8_t *b, uint32_t v, int n)
{
    while (n--) {
        *b++ = (uint8_t)v;
        v >>= 8;
    }
}
static uint32_t get(const uint8_t *b, int n)
{
    uint32_t v = 0;
    while (n--)
        v = v << 8 | b[n];
    return v;
}

void sim_card_format(bool mbr, int free_clusters)
{
    memset(disk, 0, sizeof disk);
    if (free_clusters < 0)
        return;
    part = mbr ? 2048 : 0;
    uint32_t size = BLOCKS - part;
    if (mbr) {
        disk[0][446 + 4] = 0x0C;
        put(disk[0] + 446 + 8, part, 4);
        put(disk[0] + 446 + 12, size, 4);
        put(disk[0] + 510, 0xAA55, 2);
    }
    uint8_t *b = disk[part];
    memcpy(b, "\xEB\x58\x90MSDOS5.0", 11);
    put(b + 11, 512, 2);
    b[13] = 1; /* blocks per cluster */
    put(b + 14, RESERVED, 2);
    b[16] = 2;
    b[21] = 0xF8;
    put(b + 24, 63, 2);
    put(b + 26, 255, 2);
    put(b + 28, part, 4);
    put(b + 32, size, 4);
    put(b + 36, FAT_BLOCKS, 4);
    put(b + 44, 2, 4);
    put(b + 48, 1, 2);
    put(b + 50, 6, 2);
    b[64] = 0x80;
    b[66] = 0x29;
    put(b + 67, 0x12345678, 4);
    memcpy(b + 71, "NO NAME    FAT32   ", 19);
    put(b + 510, 0xAA55, 2);
    memcpy(disk[part + 6], b, 512);
    uint8_t *info = disk[part + 1];
    put(info, 0x41615252, 4);
    put(info + 484, 0x61417272, 4);
    put(info + 488, 0xFFFFFFFF, 4);
    put(info + 492, 0xFFFFFFFF, 4);
    put(info + 510, 0xAA55, 2);
    memcpy(disk[part + 7], info, 512);
    uint32_t clusters = size - DATA;
    for (int copy = 0; copy < 2; copy++) {
        uint8_t *fat = disk[part + RESERVED + (uint32_t)copy * FAT_BLOCKS];
        put(fat, 0x0FFFFFF8, 4);
        put(fat + 4, 0x0FFFFFFF, 4);
        put(fat + 8, 0x0FFFFFFF, 4);
        if (free_clusters) /* the rest is marked as damaged */
            for (uint32_t c = 3 + (uint32_t)free_clusters; c < clusters + 2; c++)
                put(fat + 4 * c, 0x0FFFFFF7, 4);
    }
}

void sim_card_save(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(disk[part], 512, BLOCKS - part, f);
        fclose(f);
    }
}

static uint32_t next_cluster(uint32_t c)
{
    return get(disk[part + RESERVED] + 4 * c, 4) & 0x0FFFFFFF;
}

int sim_card_file(int number, char *to, int max)
{
    char name[12];
    snprintf(name, sizeof name, "OPC%05dTXT", number);
    for (uint32_t c = 2; c < 0x0FFFFFF0; c = next_cluster(c))
        for (int i = 0; i < 16; i++) {
            const uint8_t *e = disk[part + DATA + c - 2] + 32 * i;
            if (memcmp(e, name, 11))
                continue;
            int size = (int)get(e + 28, 4), n = 0;
            uint32_t at = get(e + 20, 2) << 16 | get(e + 26, 2);
            for (; n < size && n < max - 1; at = next_cluster(at))
                for (int k = 0; k < 512 && n < size && n < max - 1; k++)
                    to[n++] = (char)disk[part + DATA + at - 2][k];
            to[n] = 0;
            return size;
        }
    return -1;
}

/* ---- the wires ---- */

void sim_card_plug(void)
{
    awake = false;
    clocks = 0;
    cmd_n = reply_n = reply_at = 0;
    data_n = -1;
    busy_until = 0;
}

/* The same checks as sdcard.c, but written another way */
static uint32_t crc(const uint8_t *b, int n, int bits, uint32_t poly)
{
    uint32_t r = 0, top = 1u << (bits - 1);
    for (int i = 0; i < 8 * n; i++) {
        bool bit = b[i / 8] >> (7 - i % 8) & 1;
        bool out = r & top;
        r = r << 1 & (2 * top - 1);
        if (bit != out)
            r ^= poly;
    }
    return r;
}

static void answer(const uint8_t *b, int n)
{
    reply[0] = 0xFF; /* some clocks pass first */
    memcpy(reply + 1, b, (size_t)n);
    reply_n = n + 1;
    reply_at = 0;
}
static void answer1(uint8_t r) { answer(&r, 1); }

static void do_command(void)
{
    uint32_t v = (uint32_t)cmd[1] << 24 | (uint32_t)cmd[2] << 16 | (uint32_t)cmd[3] << 8 | cmd[4];
    int number = cmd[0] & 0x3F;
    bool was_app = app;
    uint8_t r = idle_state ? 1 : 0;
    app = false;
    if (cmd[5] != (crc(cmd, 5, 7, 0x09) << 1 | 1)) {
        sim_card.wrong_crc++;
        answer1(r | 8);
        return;
    }
    if (!awake && number != 0)
        return;
    if (number == 0) {
        awake = clocks >= 74;
        idle_state = true;
        start_tries = 0;
        if (awake)
            answer1(1);
    } else if (number == 8) {
        uint8_t a[5] = {r, 0, 0, 1, cmd[4]};
        if (sim_card.old)
            answer1(r | 4);
        else
            answer(a, 5);
    } else if (number == 55) {
        app = true;
        answer1(r);
    } else if (number == 41 && was_app) {
        if (++start_tries > 5 && (sim_card.old || v == 1u << 30))
            idle_state = false;
        answer1(idle_state ? 1 : 0);
    } else if (number == 58) {
        uint8_t a[5] = {r, sim_card.old ? 0x80 : 0xC0, 0xFF, 0x80, 0};
        answer(a, 5);
    } else if (idle_state) {
        answer1(r | 4);
    } else if (number == 16) {
        answer1(0);
    } else if (number == 13) {
        uint8_t a[2] = {0, 0};
        answer(a, 2);
    } else if (number == 17 || number == 24) {
        uint32_t block = sim_card.old ? v / 512 : v;
        if (block >= BLOCKS || (sim_card.old && v % 512)) {
            answer1(0x40);
        } else if (number == 24) {
            write_to = block;
            data_n = 0;
            answer1(0);
        } else {
            uint8_t a[518] = {0, 0xFF, 0xFE};
            sim_card.reads++;
            memcpy(a + 3, disk[block], 512);
            put(a + 515, crc(disk[block], 512, 16, 0x1021), 2);
            uint8_t t = a[515];
            a[515] = a[516];
            a[516] = t;
            if (sim_card.bad_reads > 0) {
                sim_card.bad_reads--;
                a[100] ^= 4;
            }
            answer(a, 517);
        }
    } else {
        answer1(4);
    }
}

static void block_in(uint8_t v)
{
    if (data_n == 0 && v != 0xFE)
        return; /* waiting for the start of the block */
    data[data_n++] = v;
    if (data_n < 515)
        return;
    data_n = -1;
    if (crc(data + 1, 512, 16, 0x1021) != ((uint32_t)data[513] << 8 | data[514])) {
        sim_card.wrong_crc++;
        reply[0] = 0x0B;
    } else if (sim_card.bad_writes > 0) {
        sim_card.bad_writes--;
        reply[0] = 0x0D;
    } else {
        memcpy(disk[write_to], data + 1, 512);
        sim_card.writes++;
        reply[0] = 0x05;
        busy_until = board_ms() + (uint32_t)sim_card.busy_ms;
    }
    reply_n = 1;
    reply_at = 0;
}

void bus_fast(bool f) { fast = f; }

void bus_select(bool on)
{
    selected = on;
    cmd_n = 0;
    if (!on)
        reply_n = reply_at = 0;
}

uint8_t bus_byte(uint8_t out)
{
    if (!sim_card.there || sim_card.dead)
        return 0xFF;
    if (!selected) {
        clocks += out == 0xFF ? 8 : 0;
        return 0xFF;
    }
    if (fast && idle_state)
        sim_card.too_fast++;
    if (reply_at < reply_n)
        return reply[reply_at++];
    if (board_ms() < busy_until)
        return 0;
    if (data_n >= 0) {
        block_in(out);
        return 0xFF;
    }
    if (cmd_n == 0 && (out & 0xC0) != 0x40)
        return 0xFF;
    cmd[cmd_n++] = out;
    if (cmd_n == 6) {
        cmd_n = 0;
        do_command();
    }
    return 0xFF;
}
