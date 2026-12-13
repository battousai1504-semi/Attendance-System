#pragma once

/* Minimal test harness: no dependencies, readable failures. */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_err.h"
#include "storage/kv.h"

extern int g_checks;
extern int g_failures;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_INT(actual, expected) do { \
    g_checks++; \
    const long long a_ = (long long)(actual), e_ = (long long)(expected); \
    if (a_ != e_) { \
        g_failures++; \
        fprintf(stderr, "  FAIL %s:%d: %s == %lld, expected %lld\n", \
                __FILE__, __LINE__, #actual, a_, e_); \
    } \
} while (0)

#define CHECK_STR(actual, expected) do { \
    g_checks++; \
    const char *a_ = (actual), *e_ = (expected); \
    if (a_ == NULL || strcmp(a_, e_) != 0) { \
        g_failures++; \
        fprintf(stderr, "  FAIL %s:%d: %s == \"%s\", expected \"%s\"\n", \
                __FILE__, __LINE__, #actual, a_ ? a_ : "(null)", e_); \
    } \
} while (0)

/* Fresh empty directory under the system temp dir, removed at exit. */
const char *test_temp_dir(void);
/* Copies a fixture from test/host/fixtures to dir/name. */
void test_copy_fixture(const char *fixture, const char *dir, const char *name);
/* Reads a fixture into buffer; returns its size or 0. */
size_t test_read_fixture(const char *fixture, void *buffer, size_t capacity);

/* In-memory kv_t; kv_fake_reset() empties it. */
const kv_t *kv_fake(void);
void kv_fake_reset(void);
/* Next set_blob writes these bytes instead (simulates a bad flash write). */
void kv_fake_corrupt_next_blob(void);

/* Monotonic clock fake used by platform/clock.h consumers. */
void test_set_monotonic(long long seconds);
/* Wall clock fake; 0 means NTP has not set it yet. */
void test_set_wall(time_t epoch);
