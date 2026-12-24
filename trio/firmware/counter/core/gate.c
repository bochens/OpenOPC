#include "gate.h"
#include <string.h>

void gate_clear(gate_t *g) { memset(g, 0, sizeof *g); }

void gate_block(gate_t *g, uint64_t sample, bool counts)
{
    g->open[sample / BLOCK % GATES] = counts;
    if (counts)
        g->opened++;
}

bool gate_at(const gate_t *g, uint64_t sample) { return g->open[sample / BLOCK % GATES]; }

void gate_lose(gate_t *g, uint64_t from, uint64_t to)
{
    uint64_t last = to / BLOCK;
    for (uint64_t b = from / BLOCK; b <= last && b < from / BLOCK + GATES; b++)
        if (g->open[b % GATES]) {
            g->open[b % GATES] = 0;
            g->taken_back++;
        }
}

uint32_t gate_live(const gate_t *g) { return g->opened - g->taken_back; }
