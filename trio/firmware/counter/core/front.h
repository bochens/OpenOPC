/* The screen and the three buttons. Button 1 starts and stops, 2 turns the
 * page, 3 switches the screen's light.
 *
 * Nothing here can switch a laser on. The control processor reads button 1
 * itself, and only its own reading permits a start. This side then sends the
 * same `start` that a computer would send. */
#ifndef TRIO_FRONT_H
#define TRIO_FRONT_H
#include "pages.h"

void front_init(void);
/* In the main loop. Fills in and draws at most one picture. True: send `start`. */
bool front_poll(const view_t *v, void (*pause)(void));
page_t front_page(void);
#endif
