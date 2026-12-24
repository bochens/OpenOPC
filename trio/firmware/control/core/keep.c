#include "keep.h"

#define MARK 0x54524900u          /* "TRI" */

void keep_record(keep_t k, uint32_t out[2])
{
    out[0] = MARK | (uint32_t)k.must_see_open << 7 | (uint32_t)k.empty << 6 | (k.locked & 0x3F);
    out[1] = ~out[0];
}

static int used(const uint32_t log[KEEP_RECORDS][2])
{
    int i = KEEP_RECORDS;
    while (i > 0 && log[i - 1][0] == 0xFFFFFFFFu && log[i - 1][1] == 0xFFFFFFFFu)
        i--;
    return i;
}

keep_t keep_read(const uint32_t log[KEEP_RECORDS][2])
{
    int n = used(log), i = n - 1;
    while (i >= 0 && !(log[i][0] == ~log[i][1] && (log[i][0] & 0xFFFFFF00u) == MARK))
        i--;
    if (i < 0)
        return (keep_t){true, 0, false};
    uint32_t w = log[i][0];
    return (keep_t){(w >> 7 & 1) || i < n - 1, (uint8_t)(w & 0x3F), w >> 6 & 1};
}

int keep_next(const uint32_t log[KEEP_RECORDS][2])
{
    int n = used(log);
    return n >= KEEP_EARLY && !keep_read(log).locked ? KEEP_RECORDS : n;
}
