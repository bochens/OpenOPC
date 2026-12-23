/* Remembers for the last few milliseconds which blocks of samples count, and
 * adds up the time they cover. The control processor says when a moment
 * counts: lasers steady, air speed right, covers closed. */
#ifndef TRIO_GATE_H
#define TRIO_GATE_H
#include <stdbool.h>
#include <stdint.h>

#define BLOCK 64u              /* samples */
#define GATES 1024u            /* blocks remembered, 22 ms */

typedef struct {
    volatile uint8_t open[GATES];
    volatile uint32_t opened;  /* blocks that count, since the start */
    uint32_t taken_back;       /* of those, blocks nobody could look at */
} gate_t;

void gate_clear(gate_t *g);
/* In the interrupt: the block that begins with this sample is complete. */
void gate_block(gate_t *g, uint64_t sample, bool counts);
/* In the main loop. Did this sample count? */
bool gate_at(const gate_t *g, uint64_t sample);
/* In the main loop: samples from..to were lost. They no longer count. */
void gate_lose(gate_t *g, uint64_t from, uint64_t to);
/* Blocks that counted since the start and were looked at */
uint32_t gate_live(const gate_t *g);
#endif
