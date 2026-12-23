#include "clock.h"
#include "board_api.h"

#define DAY 86400u

static int month_days(int year, int month)
{
    static const uint8_t n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    /* every fourth year is right from 1970 to 2099 */
    return n[month - 1] + (month == 2 && year % 4 == 0);
}

static uint32_t days_before_year(int year)
{
    return (uint32_t)((year - 1970) * 365 + (year - 1969) / 4);
}

date_t date_from_unix(uint32_t t)
{
    uint32_t s = t % DAY, day = t / DAY;
    date_t d = {1970, 1, 1, (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60)};
    while (days_before_year(d.year + 1) <= day)
        d.year++;
    day -= days_before_year(d.year);
    while (day >= (uint32_t)month_days(d.year, d.month))
        day -= (uint32_t)month_days(d.year, d.month++);
    d.day += (int)day;
    return d;
}

static uint32_t days(const date_t *d)
{
    uint32_t n = days_before_year(d->year) + (uint32_t)d->day - 1;
    for (int m = 1; m < d->month; m++)
        n += (uint32_t)month_days(d->year, m);
    return n;
}

uint32_t unix_from_date(const date_t *d)
{
    return days(d) * DAY + (uint32_t)(d->hour * 3600 + d->minute * 60 + d->second);
}

int date_weekday(const date_t *d)
{
    return (int)((days(d) + 3) % 7) + 1; /* 1 January 1970 was a Thursday */
}

uint32_t clock_now(void)
{
    date_t d;
    if (!board_clock_read(&d) || d.month < 1 || d.month > 12)
        return 0;
    uint32_t t = unix_from_date(&d);
    return t < CLOCK_MIN ? 0 : t;
}

bool clock_set(uint32_t t)
{
    date_t d = date_from_unix(t);
    return board_clock_write(&d);
}
