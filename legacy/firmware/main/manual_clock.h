#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

// Kept for compatibility with the attendance module. The value now comes from
// the ESP32 system clock, synchronized by Wi-Fi NTP in wifi_time.c.
void manual_clock_init(void);
time_t manual_clock_now(void);
void manual_clock_format(char *buffer, size_t buffer_size);
bool manual_clock_is_valid(void);
// Seconds since boot; keeps counting before NTP sets the wall clock.
int64_t manual_clock_monotonic_s(void);
void manual_clock_format_epoch(time_t epoch, char *buffer, size_t buffer_size);
