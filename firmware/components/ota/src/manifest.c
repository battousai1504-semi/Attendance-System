#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "ota/manifest.h"

/* Points at the value of "key": in a flat JSON object, or NULL. */
static const char *find_value(const char *json, const char *key)
{
    const size_t key_length = strlen(key);
    for (const char *cursor = strchr(json, '"'); cursor != NULL; cursor = strchr(cursor + 1, '"')) {
        if (strncmp(cursor + 1, key, key_length) != 0 || cursor[1 + key_length] != '"') continue;
        const char *value = cursor + key_length + 2;
        while (isspace((unsigned char)*value)) value++;
        if (*value != ':') continue;
        value++;
        while (isspace((unsigned char)*value)) value++;
        return value;
    }
    return NULL;
}

static bool read_bool(const char *json, const char *key, bool *out)
{
    const char *value = find_value(json, key);
    if (value == NULL) return false;
    if (strncmp(value, "true", 4) == 0) *out = true;
    else if (strncmp(value, "false", 5) == 0) *out = false;
    else return false;
    return true;
}

static bool read_string(const char *json, const char *key, char *out, size_t size)
{
    const char *value = find_value(json, key);
    if (value == NULL || *value != '"') return false;
    size_t length = 0;
    for (value++; *value != '"'; value++) {
        char c = *value;
        if (c == '\0') return false;
        if (c == '\\') {
            c = *++value;
            if (c != '"' && c != '\\' && c != '/') return false; /* URLs need no others */
        }
        if ((unsigned char)c < 0x20 || length + 1 >= size) return false;
        out[length++] = c;
    }
    out[length] = '\0';
    return true;
}

static bool read_size(const char *json, const char *key, uint32_t *out)
{
    const char *value = find_value(json, key);
    if (value == NULL || !isdigit((unsigned char)*value)) return false;
    errno = 0;
    char *end = NULL;
    const unsigned long parsed = strtoul(value, &end, 10);
    while (isspace((unsigned char)*end)) end++;
    if (errno != 0 || parsed == 0 || parsed > OTA_IMAGE_MAX || (*end != ',' && *end != '}')) {
        return false;
    }
    *out = (uint32_t)parsed;
    return true;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool read_sha256(const char *json, uint8_t out[32])
{
    char text[65];
    if (!read_string(json, "sha256", text, sizeof(text)) || strlen(text) != 64) return false;
    for (int i = 0; i < 32; i++) {
        const int high = hex_digit(text[2 * i]);
        const int low = hex_digit(text[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        out[i] = (uint8_t)(high << 4 | low);
    }
    return true;
}

bool ota_manifest_parse(const char *json, const char *current_version, ota_manifest_t *out)
{
    if (json == NULL || current_version == NULL || out == NULL) return false;
    ota_manifest_t manifest;
    memset(&manifest, 0, sizeof(manifest));
    memset(out, 0, sizeof(*out));
    bool ok = false;
    if (!read_bool(json, "ok", &ok) || !ok || !read_bool(json, "available", &manifest.available)) {
        return false;
    }
    if (!manifest.available) return true;
    if (!read_string(json, "version", manifest.version, sizeof(manifest.version)) ||
        manifest.version[0] == '\0' ||
        !read_string(json, "url", manifest.url, sizeof(manifest.url)) ||
        strncmp(manifest.url, "https://", 8) != 0 ||
        !read_size(json, "size", &manifest.size) ||
        !read_sha256(json, manifest.sha256)) {
        return false;
    }
    if (strcmp(manifest.version, current_version) == 0) return true; /* out stays "up to date" */
    *out = manifest;
    return true;
}
