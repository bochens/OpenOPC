/* Real time, from the board's battery-backed clock. Always UTC. */
#ifndef OPC_CLOCK_H
#define OPC_CLOCK_H
#include <stdbool.h>
#include <stdint.h>

/* The clock counts years from 2000 to 2099. */
typedef struct { int year, month, day, hour, minute, second; } date_t;

#define CLOCK_MIN 1735689600u  /* 2025: an earlier time can't be right */
#define CLOCK_MAX 4102444799u  /* the last second of 2099 */

/* t: seconds since 1970 */
date_t date_from_unix(uint32_t t);
uint32_t unix_from_date(const date_t *d);
/* 1 = Monday to 7 = Sunday */
int date_weekday(const date_t *d);

/* Seconds since 1970, or 0 if the clock was never set or lost its battery */
uint32_t clock_now(void);
bool clock_set(uint32_t t);
#endif
