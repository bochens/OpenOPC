/* What must survive a power cut even if nobody sends "save": that the cover
 * switches must be seen open, and that a fault has locked the lasers.
 *
 * Kept as a list of 8-byte records in one page of flash. The last good one
 * counts. An empty page or a damaged last record means: see the switches open
 * first. */
#ifndef TRIO_KEEP_H
#define TRIO_KEEP_H
#include <stdbool.h>
#include <stdint.h>

#define KEEP_RECORDS 256
#define KEEP_EARLY 200            /* from here on, erase as soon as nothing is locked */

typedef struct { bool must_see_open; uint8_t locked; } keep_t;

keep_t keep_read(const uint32_t log[KEEP_RECORDS][2]);
void keep_record(keep_t k, uint32_t out[2]);
/* Where the next record goes. KEEP_RECORDS: erase the page first. A page that
 * holds a lock is not erased early, because a power cut would forget it. */
int keep_next(const uint32_t log[KEEP_RECORDS][2]);
#endif
