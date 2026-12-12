#include "esp_timer.h"

#include "platform/clock.h"

int64_t clock_monotonic_s(void)
{
    return esp_timer_get_time() / 1000000;
}
