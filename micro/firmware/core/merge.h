/* Joins SIG_LO and SIG_BIG into one low-gain channel, sample by sample, so that
 * the pulse finder shared with OpenOPC Light needs to know only two channels.
 *
 * Both signals go down with more light. The joined one goes up, in counts of
 * SIG_LO. Up to 0.63 uA it is SIG_LO, and above that it comes from SIG_BIG.
 */
#ifndef OPC_MERGE_H
#define OPC_MERGE_H
#include <stdint.h>

#define MERGE_TOP 4095            /* joined = MERGE_TOP - SIG_LO */
#define MERGE_FULL 65535
#define MERGE_DARK (MERGE_TOP - 2047) /* SIG_LO rests at 1.65 V */
#define MERGE_SWITCH 672          /* counts below its resting level, 0.63 uA */
#define MERGE_BIG 1572            /* SIG_LO counts per count of SIG_BIG, x 64: 24.6 */

typedef struct {
    int32_t big_rest_q;           /* resting level of SIG_BIG, x 65536 */
} merge_t;

void merge_init(merge_t *m);
/* lo_rest: resting level of the joined channel, in counts */
void merge_run(merge_t *m, const uint16_t *lo, const uint16_t *big, uint16_t *out, int n, int lo_rest);
#endif
