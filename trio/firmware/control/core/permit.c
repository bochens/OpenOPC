#include "permit.h"
#include <string.h>

#define SAME_MS 30u

void permit_init(permit_t *p) { memset(p, 0, sizeof *p); p->level = true; }
void permit_end(permit_t *p) { p->given = false; }

void permit_tick(permit_t *p, bool pressed, bool cover_open, bool busy)
{
    if (p->age_ms < UINT32_MAX)
        p->age_ms++;
    bool was = p->level;
    p->same_ms = pressed == p->level ? 0 : p->same_ms + 1;
    if (p->same_ms >= SAME_MS) {
        p->level = pressed;
        p->same_ms = 0;
    }
    if (!p->level && !pressed)
        p->armed = true; /* a button that is stuck from the start never counts */
    if (p->level && !was && p->armed) {
        p->given = !p->given && !busy;
        p->age_ms = 0;
        p->presses++;
    }
    if (cover_open)
        p->given = false;
}

bool permit_near(const permit_t *p) { return p->given && p->age_ms < PERMIT_NEAR_MS; }
