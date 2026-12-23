#include "cover_log.h"

int cover_log_next(const uint32_t log[COVER_RECORDS][2])
{
    int i = COVER_RECORDS;
    while (i > 0 && log[i - 1][0] == 0xFFFFFFFFu && log[i - 1][1] == 0xFFFFFFFFu)
        i--;
    return i;
}

bool cover_log_needed(const uint32_t log[COVER_RECORDS][2])
{
    int i = cover_log_next(log);
    return i == 0 || log[i - 1][0] != COVER_FINE || log[i - 1][1] != COVER_FINE;
}
