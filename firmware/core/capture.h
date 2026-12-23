/* Keeps the raw samples around each pulse, so that they can be saved. */
#ifndef OPC_CAPTURE_H
#define OPC_CAPTURE_H
#include "detector.h"

#define CAPTURE_LEN 64      /* samples kept per pulse */
#define CAPTURE_BEFORE 24   /* of which this many before the threshold crossing.
                               The finding filter is 7 samples late. */
#define CAPTURE_TAIL 512
#ifndef CAPTURE_BLOCK
#define CAPTURE_BLOCK 1024
#endif
#define CAPTURE_WAIT 16

typedef struct {
    pulse_t pulse;
    uint16_t hi[CAPTURE_LEN], lo[CAPTURE_LEN];
} raw_pulse_t;

typedef struct {
    uint16_t hi[CAPTURE_TAIL + CAPTURE_BLOCK], lo[CAPTURE_TAIL + CAPTURE_BLOCK];
    uint64_t end;           /* sample number just after the newest sample */
    pulse_t wait[CAPTURE_WAIT];
    int waiting;
    uint32_t lost;
} capture_t;

void capture_init(capture_t *c);
/* Add the next block. Returns pointers to it inside the buffer. */
void capture_block(capture_t *c, const uint16_t *hi, const uint16_t *lo,
                   const uint16_t **hi_out, const uint16_t **lo_out);
/* Ask for the samples around a pulse found in the newest block. */
void capture_want(capture_t *c, const pulse_t *p);
/* Fetch a finished one. Returns false when none is complete yet. */
bool capture_next(capture_t *c, raw_pulse_t *out);
#endif
