#include "capture.h"
#include <string.h>

void capture_init(capture_t *c) { memset(c, 0, sizeof *c); }

void capture_block(capture_t *c, const uint16_t *hi, const uint16_t *lo,
                   const uint16_t **hi_out, const uint16_t **lo_out)
{
    memcpy(c->hi, c->hi + CAPTURE_BLOCK, CAPTURE_TAIL * sizeof c->hi[0]);
    memcpy(c->lo, c->lo + CAPTURE_BLOCK, CAPTURE_TAIL * sizeof c->lo[0]);
    memcpy(c->hi + CAPTURE_TAIL, hi, CAPTURE_BLOCK * sizeof c->hi[0]);
    memcpy(c->lo + CAPTURE_TAIL, lo, CAPTURE_BLOCK * sizeof c->lo[0]);
    c->end += CAPTURE_BLOCK;
    *hi_out = c->hi + CAPTURE_TAIL;
    *lo_out = c->lo + CAPTURE_TAIL;
}

void capture_want(capture_t *c, const pulse_t *p)
{
    if (c->waiting < CAPTURE_WAIT)
        c->wait[c->waiting++] = *p;
    else
        c->lost++;
}

bool capture_next(capture_t *c, raw_pulse_t *out)
{
    while (c->waiting > 0) {
        const pulse_t p = c->wait[0];
        int64_t oldest = (int64_t)c->end - (CAPTURE_TAIL + CAPTURE_BLOCK);
        int64_t first = (int64_t)p.start - CAPTURE_BEFORE;
        if (first + CAPTURE_LEN > (int64_t)c->end)
            return false; /* the rest arrives with the next block */
        c->waiting--;
        memmove(c->wait, c->wait + 1, (size_t)c->waiting * sizeof c->wait[0]);
        if (first < oldest || first < 0) {
            c->lost++;
            continue;
        }
        out->pulse = p;
        memcpy(out->hi, c->hi + (first - oldest), sizeof out->hi);
        memcpy(out->lo, c->lo + (first - oldest), sizeof out->lo);
        return true;
    }
    return false;
}
