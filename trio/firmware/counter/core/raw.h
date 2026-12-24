/* Keeps the raw signals of particles on the memory card, next to the results:
 * OPC00001.R01, OPC00001.R02 and so on belong to OPC00001.TXT. A new file starts
 * after 1 GB, and nothing more is written once less than 1 GB is free.
 *
 * A file is a row of records. Each is a raw_head_t and then `samples` times six
 * numbers of 16 bits, one from each sensor in the order of scatter.h. All
 * numbers have their low byte first. */
#ifndef TRIO_RAW_H
#define TRIO_RAW_H
#include "scatter.h"
#include <stdbool.h>
#include <stdint.h>

#define RAW_MOST 320           /* samples */

typedef struct {
    char mark[4];              /* "TRIO" */
    uint16_t version;          /* 1 */
    uint16_t bytes;            /* of the whole record */
    uint32_t unix_s;           /* 0 if the clock was not set */
    uint32_t one_in;           /* one of so many particles was kept */
    uint64_t time;             /* violet crossing, 1/256 of a sample since power-up */
    uint8_t kind;              /* particle_kind */
    uint8_t flags;             /* 1 a sensor hit its limit, 2 sized roughly */
    uint16_t samples;
    uint16_t violet_at;        /* sample of the violet crossing, from 0 */
    uint16_t spare;
    float um, optical_um, flight_um, misfit;
    float speed;               /* air speed / design speed */
    float flight[2];           /* green to red and red to violet, samples */
    float level[SENSORS];      /* steady level of each sensor */
} raw_head_t;

void raw_init(void);
/* one_in: keep one of so many particles, 0 = none */
void raw_add(const particle *p, const finder *f, uint32_t one_in, uint32_t unix_s);
/* From the main loop, after card_poll */
void raw_poll(void);
/* Write everything now: the supply is failing */
void raw_flush(void);
uint32_t raw_kept(void);
/* Free space on the card, or NAN. Now and then, from the main loop */
float raw_free_gb(void);
uint32_t raw_lost(void);       /* the card was too slow, or full */
#endif
