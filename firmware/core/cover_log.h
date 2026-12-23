/* Remembers, through a reset or a power cut, that a cover switch may be stuck.
 *
 * The answer is kept as a list of 8-byte records in one page of flash. Each
 * change adds a record and the last one counts, so the page is erased only
 * once per 256 changes. Anything doubtful means "needed": an empty page, or a
 * record that was cut off while it was written.
 */
#ifndef OPC_COVER_LOG_H
#define OPC_COVER_LOG_H
#include <stdbool.h>
#include <stdint.h>

#define COVER_RECORDS 256
#define COVER_NEEDED 0x4F50454Eu /* "OPEN", in both words */
#define COVER_FINE 0x46494E45u   /* "FINE" */

/* Must both cover switches be seen open before the laser may start? */
bool cover_log_needed(const uint32_t log[COVER_RECORDS][2]);
/* Where the next record goes, or COVER_RECORDS if the page is full. */
int cover_log_next(const uint32_t log[COVER_RECORDS][2]);
#endif
