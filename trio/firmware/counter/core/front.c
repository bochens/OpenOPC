#include "front.h"
#include "counter_board.h"
#include <string.h>

#define SAME_MS 30u            /* a button has to stay the same for this long */
#define ASK_MS 1500u           /* the permission must follow the press this soon */
#define TURN_MS 1000u          /* the screen wants to be turned round once a second */
#define BLINK_MS 250u

static struct {
    page_t page;
    bool light, turn, asked, dirty, refused;
    unsigned raw, down;
    uint32_t same_since, asked_ms, drawn_ms, turned_ms;
    picture_t picture;
    uint8_t message[SCREEN_BYTES];
} s;

void front_init(void)
{
    memset(&s, 0, sizeof s);
    s.light = s.dirty = true;
    s.raw = s.down = 7;        /* a button that is held at power-up counts once it was let go */
}

page_t front_page(void) { return s.page; }

/* One bit for each button that went down just now */
static unsigned presses(uint32_t now)
{
    unsigned raw = board_buttons();
    if (raw != s.raw) {
        s.raw = raw;
        s.same_since = now;
    }
    if (now - s.same_since < SAME_MS || raw == s.down)
        return 0;
    unsigned went = raw & ~s.down;
    s.down = raw;
    return went;
}

front_t front_poll(const view_t *v, void (*pause)(void))
{
    uint32_t now = board_ms();
    unsigned p = presses(now);
    front_t ask = {false, false};
    s.dirty |= p != 0 || v->refused != s.refused;
    s.refused = v->refused;
    if (p & 1) {
        s.asked = button1(s.page, v) == B1_START;
        s.asked_ms = now;
    }
    if (p & 2)
        s.page = (page_t)((s.page + 1) % PAGES);
    if (p & 4 && s.page == PAGE_WIRELESS)
        ask.wireless = true;
    else if (p & 4)
        s.light = !s.light;
    if (s.asked && now - s.asked_ms > ASK_MS)
        s.asked = false;
    if (s.asked && v->heard && (v->air.state & STATE_PERMIT)) {
        s.asked = false;
        ask.start = !(v->air.state & STATE_BUSY);
    }
    /* Before a start the light blinks, also if it was off */
    bool soon = v->heard && v->air.starts_in_s > 0;
    board_screen_light(soon ? now / BLINK_MS % 2 : s.light);

    if ((s.dirty || now - s.drawn_ms >= TURN_MS) && board_screen(NULL, 0)) {
        if (now - s.turned_ms >= TURN_MS) {
            s.turn = !s.turn;
            s.turned_ms = now;
        }
        s.dirty = false;
        s.drawn_ms = now;
        page_draw(&s.picture, s.page, v, pause);
        screen_message(s.message, &s.picture, s.turn);
        board_screen(s.message, SCREEN_BYTES);
    }
    return ask;
}
