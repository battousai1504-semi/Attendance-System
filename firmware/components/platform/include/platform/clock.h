#pragma once

/* Wall clock (set by NTP) and monotonic time since boot. The school runs on
 * Vietnam time (UTC+7, no daylight saving). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define CLOCK_TIMESTAMP_SIZE 24 /* "YYYY-MM-DD HH:MM:SS" + NUL */

void clock_init_timezone(void);

/* True once the wall clock holds a real date (year >= 2024). */
bool clock_wall_valid(void);
time_t clock_wall_now(void);

/* Seconds since boot; keeps counting before NTP sets the wall clock. */
int64_t clock_monotonic_s(void);

/* Formats a local "YYYY-MM-DD HH:MM:SS" timestamp. */
void clock_format(time_t epoch, char *out, size_t out_size);

/* Parses a local "YYYY-MM-DD HH:MM:SS" timestamp. */
bool clock_parse(const char *text, time_t *epoch_out);
