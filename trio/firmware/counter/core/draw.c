#include "draw.h"
#include <string.h>

void draw_clear(picture_t *p) { memset(p, 0, sizeof *p); }

static void dot(picture_t *p, int x, int y, ink_t ink)
{
    if (x < 0 || y < 0 || x >= WIDE || y >= TALL)
        return;
    uint8_t bit = (uint8_t)(1u << (x & 7)), *b = &p->black[y][x >> 3];
    *b = ink == BLACK ? *b | bit : ink == WHITE ? *b & (uint8_t)~bit : *b ^ bit;
}

void draw_box(picture_t *p, int x, int y, int wide, int tall, ink_t ink)
{
    for (int j = y; j < y + tall; j++)
        for (int i = x; i < x + wide; i++)
            dot(p, i, j, ink);
}

static int find(const font_t *f, char c)
{
    for (int i = 0; i < f->letters; i++)
        if (f->code[i] == (uint8_t)c)
            return i;
    return -1;
}

int text_width(const font_t *f, const char *text)
{
    int w = 0;
    for (; *text; text++) {
        int i = find(f, *text);
        w += i < 0 ? 0 : f->wide[i];
    }
    return w;
}

void draw_text(picture_t *p, const font_t *f, int x, int y, align_t align, ink_t ink, const char *text)
{
    if (align != LEFT)
        x -= text_width(f, text) / (align == CENTRE ? 2 : 1);
    int bytes = (f->tall + 7) / 8;
    for (; *text; text++) {
        int i = find(f, *text);
        if (i < 0)
            continue;
        const uint8_t *b = f->bits + f->first[i];
        for (int k = 0; k < f->wide[i]; k++, x++, b += bytes)
            for (int j = 0; j < f->tall; j++)
                if (b[j / 8] >> (j % 8) & 1)
                    dot(p, x, y + j, ink);
    }
}

void screen_message(uint8_t out[SCREEN_BYTES], const picture_t *p, bool turn)
{
    uint8_t *o = out;
    *o++ = (uint8_t)(1 | turn << 1);
    for (int y = 0; y < TALL; y++) {
        *o++ = (uint8_t)(y + 1);
        for (int i = 0; i < WIDE / 8; i++)
            *o++ = (uint8_t)~p->black[y][i]; /* a high bit is a white dot */
        *o++ = 0;
    }
    *o = 0;
}
