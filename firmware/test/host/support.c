#define _GNU_SOURCE
#include <dirent.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#include "harness.h"
#include "platform/clock.h"
#include "platform/device.h"

#ifndef FIXTURE_DIR
#error "FIXTURE_DIR must point to test/host/fixtures"
#endif

/* ---- temp dirs ---- */

#define MAX_TEMP_DIRS 64
static char s_temp_dirs[MAX_TEMP_DIRS][128];
static int s_temp_count;

static void remove_temp_dirs(void)
{
    for (int i = 0; i < s_temp_count; i++) {
        DIR *dir = opendir(s_temp_dirs[i]);
        if (dir != NULL) {
            struct dirent *entry;
            while ((entry = readdir(dir)) != NULL) {
                if (entry->d_name[0] == '.') continue;
                char path[512];
                snprintf(path, sizeof(path), "%s/%s", s_temp_dirs[i], entry->d_name);
                unlink(path);
            }
            closedir(dir);
        }
        rmdir(s_temp_dirs[i]);
    }
}

const char *test_temp_dir(void)
{
    if (s_temp_count == 0) atexit(remove_temp_dirs);
    if (s_temp_count >= MAX_TEMP_DIRS) abort();
    const char *base = getenv("TEST_TMPDIR");
    if (base == NULL) base = getenv("TMPDIR");
    if (base == NULL || strlen(base) > 100) base = "/tmp";
    snprintf(s_temp_dirs[s_temp_count], sizeof(s_temp_dirs[0]), "%s/v4hostXXXXXX", base);
    if (mkdtemp(s_temp_dirs[s_temp_count]) == NULL) abort();
    return s_temp_dirs[s_temp_count++];
}

size_t test_read_fixture(const char *fixture, void *buffer, size_t capacity)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", FIXTURE_DIR, fixture);
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "  missing fixture %s\n", path);
        return 0;
    }
    const size_t size = fread(buffer, 1, capacity, file);
    fclose(file);
    return size;
}

void test_copy_fixture(const char *fixture, const char *dir, const char *name)
{
    uint8_t buffer[8192];
    const size_t size = test_read_fixture(fixture, buffer, sizeof(buffer));
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *file = fopen(path, "wb");
    fwrite(buffer, 1, size, file);
    fclose(file);
}

/* ---- monotonic clock fake ---- */

static long long s_monotonic;

void test_set_monotonic(long long seconds)
{
    s_monotonic = seconds;
}

int64_t clock_monotonic_s(void)
{
    return s_monotonic;
}

static time_t s_wall = 1795682021; /* 2026-11-26 15:33:41 in Vietnam */

void test_set_wall(time_t epoch)
{
    s_wall = epoch;
}

time_t clock_wall_now(void)
{
    return s_wall;
}

uint32_t device_random32(void)
{
    static uint32_t next = 0x10;
    return next++;
}

/* ---- in-memory kv ---- */

#define KV_SLOTS 128
typedef struct {
    bool used;
    char ns[16];
    char key[16];
    uint8_t data[1024];
    size_t size;
    bool is_str;
} kv_entry_t;

static kv_entry_t s_entries[KV_SLOTS];
static bool s_corrupt_next_blob;

void kv_fake_reset(void)
{
    memset(s_entries, 0, sizeof(s_entries));
    s_corrupt_next_blob = false;
}

void kv_fake_corrupt_next_blob(void)
{
    s_corrupt_next_blob = true;
}

static kv_entry_t *find(const char *ns, const char *key)
{
    for (int i = 0; i < KV_SLOTS; i++) {
        if (s_entries[i].used && strcmp(s_entries[i].ns, ns) == 0 &&
            strcmp(s_entries[i].key, key) == 0) {
            return &s_entries[i];
        }
    }
    return NULL;
}

static esp_err_t put(const char *ns, const char *key, const void *data, size_t size, bool is_str)
{
    if (size > sizeof(s_entries[0].data)) return ESP_ERR_INVALID_SIZE;
    kv_entry_t *entry = find(ns, key);
    for (int i = 0; entry == NULL && i < KV_SLOTS; i++) {
        if (!s_entries[i].used) entry = &s_entries[i];
    }
    if (entry == NULL) return ESP_ERR_NO_MEM;
    entry->used = true;
    snprintf(entry->ns, sizeof(entry->ns), "%s", ns);
    snprintf(entry->key, sizeof(entry->key), "%s", key);
    memcpy(entry->data, data, size);
    entry->size = size;
    entry->is_str = is_str;
    return ESP_OK;
}

static esp_err_t get(const char *ns, const char *key, void *out, size_t *size)
{
    kv_entry_t *entry = find(ns, key);
    if (entry == NULL) return ESP_ERR_NOT_FOUND;
    if (*size < entry->size) return ESP_ERR_INVALID_SIZE;
    memcpy(out, entry->data, entry->size);
    *size = entry->size;
    return ESP_OK;
}

static esp_err_t f_get_blob(void *c, const char *ns, const char *key, void *out, size_t *size)
{
    (void)c;
    return get(ns, key, out, size);
}

static esp_err_t f_set_blob(void *c, const char *ns, const char *key, const void *data, size_t size)
{
    (void)c;
    if (s_corrupt_next_blob) {
        s_corrupt_next_blob = false;
        uint8_t copy[1024];
        memcpy(copy, data, size);
        copy[size / 2] ^= 0xff;
        return put(ns, key, copy, size, false);
    }
    return put(ns, key, data, size, false);
}

static esp_err_t f_get_u8(void *c, const char *ns, const char *key, uint8_t *out)
{
    (void)c;
    size_t size = 1;
    return get(ns, key, out, &size);
}

static esp_err_t f_set_u8(void *c, const char *ns, const char *key, uint8_t value)
{
    (void)c;
    return put(ns, key, &value, 1, false);
}

static esp_err_t f_get_str(void *c, const char *ns, const char *key, char *out, size_t *size)
{
    (void)c;
    return get(ns, key, out, size);
}

static esp_err_t f_set_str(void *c, const char *ns, const char *key, const char *value)
{
    (void)c;
    return put(ns, key, value, strlen(value) + 1, true);
}

static esp_err_t f_erase_key(void *c, const char *ns, const char *key)
{
    (void)c;
    kv_entry_t *entry = find(ns, key);
    if (entry != NULL) memset(entry, 0, sizeof(*entry));
    return ESP_OK;
}

static esp_err_t f_erase_all(void *c, const char *ns)
{
    (void)c;
    for (int i = 0; i < KV_SLOTS; i++) {
        if (s_entries[i].used && strcmp(s_entries[i].ns, ns) == 0) {
            memset(&s_entries[i], 0, sizeof(s_entries[i]));
        }
    }
    return ESP_OK;
}

const kv_t *kv_fake(void)
{
    static const kv_t store = {
        .context = NULL,
        .get_blob = f_get_blob, .set_blob = f_set_blob,
        .get_u8 = f_get_u8, .set_u8 = f_set_u8,
        .get_str = f_get_str, .set_str = f_set_str,
        .erase_key = f_erase_key, .erase_all = f_erase_all,
    };
    return &store;
}
