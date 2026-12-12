#include <stdio.h>
#include <string.h>

#include "platform/text.h"

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool text_url_decode(const char *src, size_t src_len, char *dst, size_t dst_size)
{
    if (src == NULL || dst == NULL || dst_size == 0) return false;
    size_t out = 0;
    for (size_t index = 0; index < src_len; index++) {
        unsigned char decoded;
        if (src[index] == '+') {
            decoded = ' ';
        } else if (src[index] == '%') {
            if (index + 2 >= src_len) return false;
            const int high = hex_value(src[index + 1]);
            const int low = hex_value(src[index + 2]);
            if (high < 0 || low < 0) return false;
            decoded = (unsigned char)((high << 4) | low);
            index += 2;
        } else {
            decoded = (unsigned char)src[index];
        }
        if (decoded == '\0' || out + 1 >= dst_size) return false;
        dst[out++] = (char)decoded;
    }
    dst[out] = '\0';
    return true;
}

bool text_form_get(const char *body, const char *key, char *out, size_t out_size)
{
    if (body == NULL || key == NULL) return false;
    const size_t key_len = strlen(key);
    const char *field = body;
    while (*field != '\0') {
        const char *end = strchr(field, '&');
        if (end == NULL) end = field + strlen(field);
        const char *equals = memchr(field, '=', (size_t)(end - field));
        if (equals != NULL && (size_t)(equals - field) == key_len &&
            strncmp(field, key, key_len) == 0) {
            return text_url_decode(equals + 1, (size_t)(end - equals - 1), out, out_size);
        }
        field = *end == '&' ? end + 1 : end;
    }
    return false;
}

bool text_json_append_string(char *out, size_t out_size, size_t *length, const char *value)
{
    if (out == NULL || length == NULL || value == NULL || *length >= out_size) return false;
    size_t used = *length;
    const size_t limit = out_size - 1; /* keep room for the terminator */
#define PUT(c) do { if (used >= limit) return false; out[used++] = (c); } while (0)
    PUT('"');
    for (const unsigned char *p = (const unsigned char *)value; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            PUT('\\');
            PUT((char)*p);
        } else if (*p < 0x20) {
            char escaped[7];
            snprintf(escaped, sizeof(escaped), "\\u%04x", *p);
            for (int i = 0; i < 6; i++) PUT(escaped[i]);
        } else {
            PUT((char)*p);
        }
    }
    PUT('"');
#undef PUT
    out[used] = '\0';
    *length = used;
    return true;
}

bool text_is_record_field(const char *value)
{
    if (value == NULL || value[0] == '\0') return false;
    const unsigned char *p = (const unsigned char *)value;
    while (*p != '\0') {
        if (*p < 0x20 || *p == 0x7f || *p == '|') return false;
        size_t continuation;
        if (*p < 0x80) continuation = 0;
        else if (*p >= 0xc2 && *p <= 0xdf) continuation = 1;
        else if (*p >= 0xe0 && *p <= 0xef) continuation = 2;
        else if (*p >= 0xf0 && *p <= 0xf4) continuation = 3;
        else return false;
        p++;
        for (size_t i = 0; i < continuation; i++, p++) {
            if ((*p & 0xc0) != 0x80) return false;
        }
    }
    return true;
}

bool text_copy_trimmed(const char *start, const char *end, char *out, size_t out_size)
{
    if (start == NULL || end == NULL || out == NULL || end < start) return false;
    while (start < end && (*start == ' ' || *start == '\t')) start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
    const size_t length = (size_t)(end - start);
    if (length >= out_size) return false;
    memcpy(out, start, length);
    out[length] = '\0';
    return true;
}
