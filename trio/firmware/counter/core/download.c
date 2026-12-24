#include "download.h"
#include "card.h"
#include "counter_board.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>

#define PIECE 768u             /* divisible by 3 and, so that FatFs reads whole blocks often, by 256 */
#define NAME 12u               /* OPC00001.TXT */

static struct {
    bool list, listing, open;
    char want[NAME + 1], name[NAME + 1];
    uint32_t from;
    int room;                  /* of the radio's line when it is empty */
    DIR dir;
    FIL file;
} d;

void download_init(void)
{
    memset(&d, 0, sizeof d);
}

static bool good_name(const char *t, size_t n)
{
    if (n != NAME || memcmp(t, "OPC", 3) || memcmp(t + 8, ".TXT", 4))
        return false;
    return strspn(t + 3, "0123456789") == 5;
}

bool download_ask(const char *t)
{
    if (!strcmp(t, "files")) {
        d.list = true;
        return true;
    }
    if (!strcmp(t, "file stop")) {
        download_stop();
        return true;
    }
    if (strncmp(t, "file ", 5))
        return false;
    t += 5;
    size_t n = strcspn(t, " ");
    uint32_t from = 0;
    if (!good_name(t, n))
        return false;
    if (t[n]) {
        const char *p = t + n + 1;
        size_t digits = strspn(p, "0123456789");
        if (!digits || digits > 9 || p[digits])
            return false;
        for (; *p; p++)
            from = from * 10 + (uint32_t)(*p - '0');
    }
    memcpy(d.want, t, NAME);
    d.want[NAME] = 0;
    d.from = from;
    return true;
}

/* The files are only read, so leaving them open does no harm. */
void download_stop(void)
{
    d.list = d.listing = d.open = false;
    *d.want = 0;
}

static void say(const char *text, int n) { board_radio_write(text, n); }

static void failed(const char *name)
{
    char t[80];
    d.open = false;
    say(t, snprintf(t, sizeof t, "{\"type\":\"error\",\"message\":\"can't read %s\"}\n", name));
}

static void list(void)
{
    char t[80];
    FILINFO info;
    if (d.list) {
        d.list = false;
        d.listing = f_opendir(&d.dir, "") == FR_OK;
        if (!d.listing) {
            failed("the card");
            return;
        }
    }
    while (board_radio_room() > d.room / 2) {
        if (f_readdir(&d.dir, &info) != FR_OK || !info.fname[0]) {
            d.listing = false;
            say("{\"type\":\"files_end\"}\n", 21);
            return;
        }
        if (good_name(info.fname, strlen(info.fname)))
            say(t, snprintf(t, sizeof t, "{\"type\":\"file\",\"name\":\"%s\",\"bytes\":%lu}\n", info.fname,
                            (unsigned long)info.fsize));
    }
}

static void piece(void)
{
    static const char sign[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t b[PIECE + 2];
    char t[PIECE / 3 * 4 + 96];
    UINT got = 0;
    unsigned long at = (unsigned long)f_tell(&d.file);
    if (f_read(&d.file, b, PIECE, &got) != FR_OK) {
        failed(d.name);
        return;
    }
    if (!got) {
        d.open = false;
        say(t, snprintf(t, sizeof t, "{\"type\":\"file_end\",\"name\":\"%s\",\"bytes\":%lu}\n", d.name, at));
        return;
    }
    b[got] = b[got + 1] = 0;
    int n = snprintf(t, sizeof t, "{\"type\":\"piece\",\"name\":\"%s\",\"at\":%lu,\"data\":\"", d.name, at);
    for (UINT i = 0; i < got; i += 3) {
        uint32_t w = (uint32_t)b[i] << 16 | (uint32_t)b[i + 1] << 8 | b[i + 2];
        t[n++] = sign[w >> 18];
        t[n++] = sign[w >> 12 & 63];
        t[n++] = i + 1 < got ? sign[w >> 6 & 63] : '=';
        t[n++] = i + 2 < got ? sign[w & 63] : '=';
    }
    memcpy(t + n, "\"}\n", 3);
    say(t, n + 3);
}

void download_poll(void)
{
    int room = board_radio_room();
    d.room = room > d.room ? room : d.room;
    if (!d.list && !d.listing && !d.open && !*d.want)
        return;
    if (card_state() != CARD_READY && card_state() != CARD_FULL) {
        download_stop();
        failed("the card");
        return;
    }
    if (d.list || d.listing)
        list();
    if (*d.want) {
        memcpy(d.name, d.want, sizeof d.name);
        *d.want = 0;
        d.open = f_open(&d.file, d.name, FA_READ) == FR_OK;
        if (!d.open || d.from > f_size(&d.file) || f_lseek(&d.file, d.from) != FR_OK)
            failed(d.name);
    }
    if (d.open && room > d.room / 2)
        piece();
}
