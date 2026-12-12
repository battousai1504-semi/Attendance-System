#pragma once

/* Small text utilities shared by the portal, the cloud client and storage
 * codecs. All functions are pure and never allocate. */

#include <stdbool.h>
#include <stddef.h>

/* Decodes application/x-www-form-urlencoded text ('+' is a space, %XX a
 * byte). Fails on a malformed escape, an encoded NUL or a too-small dst. */
bool text_url_decode(const char *src, size_t src_len, char *dst, size_t dst_size);

/* Finds key in a form body ("a=1&b=2") and URL-decodes its value. */
bool text_form_get(const char *body, const char *key, char *out, size_t out_size);

/* Appends value as a JSON string literal (with quotes) at out+*length.
 * Escapes quote, backslash and control characters. Returns false, leaving
 * *length unchanged, when it does not fit. */
bool text_json_append_string(char *out, size_t out_size, size_t *length, const char *value);

/* Non-empty, valid UTF-8, no control characters and no '|' (the field
 * separator of stored records). */
bool text_is_record_field(const char *value);

/* Copies [start, end) without surrounding spaces and tabs. */
bool text_copy_trimmed(const char *start, const char *end, char *out, size_t out_size);
