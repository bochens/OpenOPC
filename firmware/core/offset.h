/* Subtracts the steady stray light from the high-gain channel, by setting
 * BASE_SET so that its steady level rests at OFFSET_REST counts. */
#ifndef OPC_OFFSET_H
#define OPC_OFFSET_H
#include <stdbool.h>
#include <stdint.h>

#define OFFSET_REST 300.0f    /* counts, 0.24 V: clear of the amplifier's floor */

typedef struct {
    uint16_t code;            /* 12-bit setting for BASE_SET */
    float wait_s;
    int trim;                 /* correction for an inexact converter */
    bool ready;
} offset_t;

void offset_init(offset_t *o);   /* find the level again from scratch */
/* Call every 0.1 s with the steady levels in counts. Returns true when the
 * setting changed by more than a small step, so the detector must relearn. */
bool offset_tick(offset_t *o, float hi_level, float lo_level, float dt);
#endif
