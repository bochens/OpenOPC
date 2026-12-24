/* The screen and the three buttons. Button 1 starts and stops, 2 turns the
 * page, 3 switches the screen's light, or the radio on its page. In the guided
 * calibration they do what the screen says.
 *
 * Nothing here can switch a laser on. The control processor reads button 1
 * itself, and only its own reading permits a start. This side then sends the
 * same command that a computer would send. */
#ifndef TRIO_FRONT_H
#define TRIO_FRONT_H
#include "pages.h"

void front_init(void);
typedef struct {
    const char *command;       /* send this. NULL: nothing */
    bool store;                /* store what the test spheres gave */
    bool no_press;             /* the control processor did not take button 1 */
    bool wireless;             /* switch the radio on or off */
} front_t;
/* In the main loop. Draws at most one picture. Says what the buttons ask for. */
front_t front_poll(const view_t *v, void (*pause)(void));
page_t front_page(void);
void front_show(page_t page);
#endif
