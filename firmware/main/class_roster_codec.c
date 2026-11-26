#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "class_roster_codec.h"

bool class_roster_text_field_valid(const char *value)
{
    if (value == NULL || value[0] == '\0') return false;
    const unsigned char *p = (const unsigned char *)value;
    while (*p != '\0') {
        if (*p < 0x20 || *p == 0x7f || *p == '|') return false;
        size_t continuation;
        if (*p < 0x80) {
            continuation = 0;
        } else if (*p >= 0xc2 && *p <= 0xdf) {
            continuation = 1;
        } else if (*p >= 0xe0 && *p <= 0xef) {
            continuation = 2;
        } else if (*p >= 0xf0 && *p <= 0xf4) {
            continuation = 3;
        } else {
            return false;
        }
        p++;
        for (size_t index = 0; index < continuation; index++, p++) {
            if ((*p & 0xc0) != 0x80) return false;
        }
    }
    return true;
}

/* Copies [start, end) without surrounding spaces/tabs. */
static bool copy_trimmed(const char *start, const char *end, char *out,
                         size_t out_size)
{
    while (start < end && (*start == ' ' || *start == '\t')) start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
    const size_t length = (size_t)(end - start);
    if (length >= out_size) return false;
    memcpy(out, start, length);
    out[length] = '\0';
    return true;
}

static int compare_entries(const void *left, const void *right)
{
    const class_roster_entry_t *a = left;
    const class_roster_entry_t *b = right;
    return (int)a->id - (int)b->id;
}

static class_roster_error_t parse_line(const char *start, const char *end,
                                       class_roster_entry_t *entry)
{
    const char *first = memchr(start, '|', (size_t)(end - start));
    if (first == NULL) return CLASS_ROSTER_ERR_FORMAT;
    const char *second = memchr(first + 1, '|', (size_t)(end - first - 1));
    if (second == NULL) return CLASS_ROSTER_ERR_FORMAT;
    if (memchr(second + 1, '|', (size_t)(end - second - 1)) != NULL) {
        return CLASS_ROSTER_ERR_FORMAT;
    }

    char id_text[8];
    if (!copy_trimmed(start, first, id_text, sizeof(id_text)) ||
        id_text[0] == '\0') {
        return CLASS_ROSTER_ERR_ID;
    }
    char *id_end = NULL;
    const long id = strtol(id_text, &id_end, 10);
    if (*id_end != '\0' || id_text[0] == '-' || id_text[0] == '+' ||
        id < 1 || id > CLASS_ROSTER_MAX_ID) {
        return CLASS_ROSTER_ERR_ID;
    }
    entry->id = (uint16_t)id;
    if (!copy_trimmed(first + 1, second, entry->name, sizeof(entry->name)) ||
        !class_roster_text_field_valid(entry->name)) {
        return CLASS_ROSTER_ERR_NAME;
    }
    if (!copy_trimmed(second + 1, end, entry->class_name,
                      sizeof(entry->class_name)) ||
        !class_roster_text_field_valid(entry->class_name)) {
        return CLASS_ROSTER_ERR_CLASS;
    }
    return CLASS_ROSTER_OK;
}

class_roster_error_t class_roster_parse(const char *text, size_t length,
                                        class_roster_t *out,
                                        size_t *error_line)
{
    if (error_line != NULL) *error_line = 0;
    if (text == NULL || out == NULL) return CLASS_ROSTER_ERR_FORMAT;
    memset(out, 0, sizeof(*out));
    if (memchr(text, '\0', length) != NULL) return CLASS_ROSTER_ERR_FORMAT;

    const char *cursor = text;
    const char *limit = text + length;
    if (length >= 3 && (unsigned char)text[0] == 0xef &&
        (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf) {
        cursor += 3; /* UTF-8 BOM written by some spreadsheet exports */
    }
    bool seen[CLASS_ROSTER_MAX_ID + 1] = {false};
    size_t line_number = 0;
    while (cursor < limit) {
        line_number++;
        const char *line_end = memchr(cursor, '\n', (size_t)(limit - cursor));
        if (line_end == NULL) line_end = limit;
        const char *content_end = line_end;
        if (content_end > cursor && content_end[-1] == '\r') content_end--;

        const char *first = cursor;
        while (first < content_end && (*first == ' ' || *first == '\t')) first++;
        if (first < content_end && *first != '#') {
            class_roster_entry_t entry;
            memset(&entry, 0, sizeof(entry));
            class_roster_error_t error = parse_line(cursor, content_end, &entry);
            if (error == CLASS_ROSTER_OK && seen[entry.id]) {
                error = CLASS_ROSTER_ERR_DUPLICATE;
            }
            if (error != CLASS_ROSTER_OK) {
                if (error_line != NULL) *error_line = line_number;
                memset(out, 0, sizeof(*out));
                return error;
            }
            seen[entry.id] = true;
            out->entries[out->count++] = entry;
        }
        cursor = line_end < limit ? line_end + 1 : limit;
    }
    if (out->count == 0) return CLASS_ROSTER_ERR_EMPTY;
    qsort(out->entries, out->count, sizeof(out->entries[0]), compare_entries);
    return CLASS_ROSTER_OK;
}

size_t class_roster_serialize(const class_roster_t *roster, char *out,
                              size_t out_size)
{
    size_t needed = 0;
    if (out != NULL && out_size > 0) out[0] = '\0';
    if (roster == NULL) return 0;
    for (uint16_t index = 0; index < roster->count; index++) {
        const class_roster_entry_t *entry = &roster->entries[index];
        char line[16 + STUDENT_NAME_MAX + STUDENT_CLASS_MAX];
        const int written = snprintf(line, sizeof(line), "%u|%s|%s\n",
                                     (unsigned)entry->id, entry->name,
                                     entry->class_name);
        if (written < 0) return 0;
        if (out != NULL && needed + (size_t)written < out_size) {
            memcpy(out + needed, line, (size_t)written + 1);
        }
        needed += (size_t)written;
    }
    return needed;
}

const class_roster_entry_t *class_roster_find(const class_roster_t *roster,
                                              uint16_t id)
{
    if (roster == NULL) return NULL;
    for (uint16_t index = 0; index < roster->count; index++) {
        if (roster->entries[index].id == id) return &roster->entries[index];
    }
    return NULL;
}

const char *class_roster_error_code(class_roster_error_t error)
{
    switch (error) {
        case CLASS_ROSTER_OK: return "ok";
        case CLASS_ROSTER_ERR_FORMAT: return "roster_format";
        case CLASS_ROSTER_ERR_ID: return "roster_invalid_id";
        case CLASS_ROSTER_ERR_DUPLICATE: return "roster_duplicate_id";
        case CLASS_ROSTER_ERR_NAME: return "roster_invalid_name";
        case CLASS_ROSTER_ERR_CLASS: return "roster_invalid_class";
        case CLASS_ROSTER_ERR_EMPTY: return "roster_empty";
        default: return "roster_error";
    }
}
