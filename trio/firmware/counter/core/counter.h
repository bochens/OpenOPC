/* The counter: finds particles in the samples, adds them up, and sends results
 * to a computer and to the memory card. The control processor runs everything
 * else. Lines from the computer go to it, and its answers come back. */
#ifndef TRIO_COUNTER_H
#define TRIO_COUNTER_H
#include "scatter.h"
#include <stdbool.h>
#include <stdint.h>

/* The converters write here: sample n of a sensor is at n % HISTORY. */
extern int16_t counter_past[SENSORS][HISTORY];

void counter_init(void);
/* In the interrupt, for every block of 64 samples: so many are there since the
 * start, and the control processor's TRIG line was high all the time. */
void counter_block(uint64_t taken, bool counts);
/* In the main loop */
void counter_poll(void);
void counter_link_byte(uint8_t b);
void counter_host_byte(char b);
void counter_radio_byte(char b);
/* The converters stopped and were started again, with sample 0. Call it with
 * the interrupt off. */
void counter_restart(void);
#endif
