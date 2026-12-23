/* Who may switch the lasers on. Commands come from the other processor, and it
 * also talks to the radio. So this processor looks at the button on the
 * instrument itself: without a press, no command starts the lasers. */
#ifndef TRIO_PERMIT_H
#define TRIO_PERMIT_H
#include <stdbool.h>
#include <stdint.h>

#define PERMIT_NEAR_MS 10000u     /* after a press, somebody stands next to it */
#define PERMIT_WARN_MS 10000u     /* otherwise it warns this long before a start */

typedef struct {
    bool level, armed;            /* the button, once it was the same for 30 ms. armed: seen released */
    uint32_t same_ms;
    volatile bool given;
    volatile uint32_t age_ms;     /* since the press that gave it */
    volatile uint32_t presses;    /* all of them */
} permit_t;

void permit_init(permit_t *p);
/* Every ms. busy: lasers or pump are on, or about to be. A press then stops
 * everything and takes the permission back. A second press takes it back too. */
void permit_tick(permit_t *p, bool pressed, bool cover_open, bool busy);
void permit_end(permit_t *p);
bool permit_near(const permit_t *p);
#endif
