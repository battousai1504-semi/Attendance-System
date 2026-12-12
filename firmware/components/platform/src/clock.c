#include <stdio.h>
#include <stdlib.h>

#include "platform/clock.h"

void clock_init_timezone(void)
{
    setenv("TZ", "ICT-7", 1);
    tzset();
}

time_t clock_wall_now(void)
{
    return time(NULL);
}

bool clock_wall_valid(void)
{
    const time_t now = clock_wall_now();
    struct tm local;
    if (localtime_r(&now, &local) == NULL) return false;
    return local.tm_year >= 2024 - 1900;
}

void clock_format(time_t epoch, char *out, size_t out_size)
{
    if (out == NULL || out_size == 0) return;
    struct tm local;
    if (localtime_r(&epoch, &local) == NULL ||
        strftime(out, out_size, "%Y-%m-%d %H:%M:%S", &local) == 0) {
        out[0] = '\0';
    }
}

bool clock_parse(const char *text, time_t *epoch_out)
{
    int year, month, day, hour, minute, second;
    char extra;
    if (text == NULL || epoch_out == NULL ||
        sscanf(text, "%4d-%2d-%2d %2d:%2d:%2d%c",
               &year, &month, &day, &hour, &minute, &second, &extra) != 6) {
        return false;
    }
    struct tm value = {
        .tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day,
        .tm_hour = hour, .tm_min = minute, .tm_sec = second, .tm_isdst = -1,
    };
    const time_t epoch = mktime(&value);
    if (epoch == (time_t)-1) return false;
    *epoch_out = epoch;
    return true;
}
