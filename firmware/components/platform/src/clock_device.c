/* The two clock sources that host tests replace with fakes. */

#include "esp_timer.h"

#include "platform/clock.h"

time_t clock_wall_now(void)
{
    return time(NULL);
}

int64_t clock_monotonic_s(void)
{
    return esp_timer_get_time() / 1000000;
}
