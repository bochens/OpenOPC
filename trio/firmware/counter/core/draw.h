/* A black and white picture for the screen, and drawing in it. */
#ifndef TRIO_DRAW_H
#define TRIO_DRAW_H
#include <stdbool.h>
#include <stdint.h>

#define WIDE 400
#define TALL 240

typedef struct {
    uint8_t black[TALL][WIDE / 8]; /* one bit for each dot, the left one lowest */
} picture_t;

typedef struct {
    uint8_t tall, letters;
    const uint8_t *code, *wide;
    const uint16_t *first;
    const uint8_t *bits;      /* column by column */
} font_t;
extern const font_t font_small, font_bold, font_middle, font_big;

/* Letters outside the plain ones, for use in texts */
#define DEGREES "\xB0"
#define MICRO "\xB5"
#define CUBED "\xB3"

typedef enum { LEFT, CENTRE, RIGHT } align_t;
typedef enum { BLACK, WHITE, INVERT } ink_t;

void draw_clear(picture_t *p);
void draw_box(picture_t *p, int x, int y, int wide, int tall, ink_t ink);
int text_width(const font_t *f, const char *text);
/* y: the top of the letters. align: which part of the text is at x. */
void draw_text(picture_t *p, const font_t *f, int x, int y, align_t align, ink_t ink, const char *text);

/* The message that shows a picture on the screen (Sharp LS027B7DH01A), sent
 * lowest bit first. The screen wants `turn` to change about once a second. */
#define SCREEN_BYTES (2 + TALL * (WIDE / 8 + 2))
void screen_message(uint8_t out[SCREEN_BYTES], const picture_t *p, bool turn);
#endif
