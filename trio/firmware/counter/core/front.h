/* The screen and the three buttons. Button 1 starts and stops, 2 turns the
 * page, 3 switches the screen's light, or the radio on its page.
 *
 * Nothing here can switch a laser on. The control processor reads button 1
 * itself, and only its own reading permits a start. This side then sends the
 * same `start` that a computer would send. */
#ifndef TRIO_FRONT_H
#define TRIO_FRONT_H
#include "pages.h"

void front_init(void);
typedef struct {
    bool start;                /* send `start` */
    bool wireless;             /* switch the radio on or off */
} front_t;
/* In the main loop. Draws at most one picture. Says what the buttons ask for. */
front_t front_poll(const view_t *v, void (*pause)(void));
page_t front_page(void);
#endif
