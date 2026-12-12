#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/text.h"
#include "storage/file_util.h"
#include "storage/roster.h"

/* ---- pure codec ---- */

static int compare_entries(const void *left, const void *right)
{
    return (int)((const roster_entry_t *)left)->id - (int)((const roster_entry_t *)right)->id;
}

static roster_error_t parse_line(const char *start, const char *end, roster_entry_t *entry)
{
    const char *first = memchr(start, '|', (size_t)(end - start));
    if (first == NULL) return ROSTER_ERR_FORMAT;
    const char *second = memchr(first + 1, '|', (size_t)(end - first - 1));
    if (second == NULL || memchr(second + 1, '|', (size_t)(end - second - 1)) != NULL) {
        return ROSTER_ERR_FORMAT;
    }
    char id_text[8];
    if (!text_copy_trimmed(start, first, id_text, sizeof(id_text)) || id_text[0] == '\0' ||
        id_text[0] == '-' || id_text[0] == '+') {
        return ROSTER_ERR_ID;
    }
    char *id_end = NULL;
    const long id = strtol(id_text, &id_end, 10);
    if (*id_end != '\0' || id < 1 || id > IDENTITY_MAX) return ROSTER_ERR_ID;
    entry->id = (uint16_t)id;
    if (!text_copy_trimmed(first + 1, second, entry->name, sizeof(entry->name)) ||
        !text_is_record_field(entry->name)) {
        return ROSTER_ERR_NAME;
    }
    if (!text_copy_trimmed(second + 1, end, entry->class_name, sizeof(entry->class_name)) ||
        !text_is_record_field(entry->class_name)) {
        return ROSTER_ERR_CLASS;
    }
    return ROSTER_OK;
}

roster_error_t roster_parse(const char *text, size_t length, roster_t *out, size_t *error_line)
{
    if (error_line != NULL) *error_line = 0;
    if (text == NULL || out == NULL) return ROSTER_ERR_FORMAT;
    memset(out, 0, sizeof(*out));
    if (memchr(text, '\0', length) != NULL) return ROSTER_ERR_FORMAT;

    const char *cursor = text;
    const char *limit = text + length;
    if (length >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0) cursor += 3; /* UTF-8 BOM */
    bool seen[IDENTITY_MAX + 1] = {false};
    size_t line = 0;
    while (cursor < limit) {
        line++;
        const char *line_end = memchr(cursor, '\n', (size_t)(limit - cursor));
        if (line_end == NULL) line_end = limit;
        const char *content_end = line_end;
        if (content_end > cursor && content_end[-1] == '\r') content_end--;
        const char *first = cursor;
        while (first < content_end && (*first == ' ' || *first == '\t')) first++;
        if (first < content_end && *first != '#') {
            roster_entry_t entry;
            memset(&entry, 0, sizeof(entry));
            roster_error_t error = parse_line(cursor, content_end, &entry);
            if (error == ROSTER_OK && seen[entry.id]) error = ROSTER_ERR_DUPLICATE;
            if (error != ROSTER_OK) {
                if (error_line != NULL) *error_line = line;
                memset(out, 0, sizeof(*out));
                return error;
            }
            seen[entry.id] = true;
            out->entries[out->count++] = entry;
        }
        cursor = line_end < limit ? line_end + 1 : limit;
    }
    if (out->count == 0) return ROSTER_ERR_EMPTY;
    qsort(out->entries, out->count, sizeof(out->entries[0]), compare_entries);
    return ROSTER_OK;
}

size_t roster_serialize(const roster_t *roster, char *out, size_t out_size)
{
    size_t needed = 0;
    if (out != NULL && out_size > 0) out[0] = '\0';
    if (roster == NULL) return 0;
    for (uint16_t i = 0; i < roster->count; i++) {
        const roster_entry_t *entry = &roster->entries[i];
        char line[16 + IDENTITY_NAME_SIZE + IDENTITY_CLASS_SIZE];
        const int written = snprintf(line, sizeof(line), "%u|%s|%s\n",
                                     (unsigned)entry->id, entry->name, entry->class_name);
        if (written < 0) return 0;
        if (out != NULL && needed + (size_t)written < out_size) {
            memcpy(out + needed, line, (size_t)written + 1);
        }
        needed += (size_t)written;
    }
    return needed;
}

const roster_entry_t *roster_find(const roster_t *roster, uint16_t id)
{
    if (roster == NULL) return NULL;
    for (uint16_t i = 0; i < roster->count; i++) {
        if (roster->entries[i].id == id) return &roster->entries[i];
    }
    return NULL;
}

const char *roster_error_code(roster_error_t error)
{
    switch (error) {
        case ROSTER_OK: return "ok";
        case ROSTER_ERR_FORMAT: return "roster_format";
        case ROSTER_ERR_ID: return "roster_invalid_id";
        case ROSTER_ERR_DUPLICATE: return "roster_duplicate_id";
        case ROSTER_ERR_NAME: return "roster_invalid_name";
        case ROSTER_ERR_CLASS: return "roster_invalid_class";
        case ROSTER_ERR_EMPTY: return "roster_empty";
    }
    return "roster_error";
}

/* ---- store ---- */

static esp_err_t load_path(const char *path, roster_t *out)
{
    char *text = malloc(ROSTER_MAX_BYTES + 1);
    if (text == NULL) return ESP_ERR_NO_MEM;
    size_t length = 0;
    esp_err_t error = file_read_all(path, text, ROSTER_MAX_BYTES + 1, &length);
    if (error == ESP_OK && length > ROSTER_MAX_BYTES) error = ESP_ERR_INVALID_SIZE;
    if (error == ESP_OK && roster_parse(text, length, out, NULL) != ROSTER_OK) {
        error = ESP_ERR_INVALID_STATE;
    }
    free(text);
    return error;
}

esp_err_t roster_load(const char *dir, roster_t *out)
{
    if (dir == NULL || out == NULL) return ESP_ERR_INVALID_ARG;
    char path[FILE_PATH_MAX], temp[FILE_PATH_MAX];
    file_join(path, dir, "class_roster.txt");
    file_join(temp, dir, "class_roster.tmp");
    memset(out, 0, sizeof(*out));
    esp_err_t error = load_path(path, out);
    if (error == ESP_ERR_NOT_FOUND) {
        /* Power lost between remove() and rename(): the synced copy remains. */
        error = load_path(temp, out);
        if (error == ESP_OK) rename(temp, path);
    }
    if (error != ESP_OK) memset(out, 0, sizeof(*out));
    return error;
}

esp_err_t roster_replace(const char *dir, const char *text, size_t length,
                         roster_t *out, roster_error_t *parse_error, size_t *error_line)
{
    if (parse_error != NULL) *parse_error = ROSTER_OK;
    if (dir == NULL || text == NULL || out == NULL) return ESP_ERR_INVALID_ARG;
    if (length > ROSTER_MAX_BYTES) return ESP_ERR_INVALID_SIZE;

    roster_t *candidate = malloc(sizeof(*candidate));
    char *canonical = malloc(ROSTER_MAX_BYTES + 1);
    esp_err_t error = ESP_OK;
    if (candidate == NULL || canonical == NULL) {
        error = ESP_ERR_NO_MEM;
        goto done;
    }
    const roster_error_t parsed = roster_parse(text, length, candidate, error_line);
    if (parsed != ROSTER_OK) {
        if (parse_error != NULL) *parse_error = parsed;
        error = ESP_ERR_INVALID_ARG;
        goto done;
    }
    const size_t canonical_length = roster_serialize(candidate, canonical, ROSTER_MAX_BYTES + 1);
    if (canonical_length > ROSTER_MAX_BYTES) {
        error = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    char path[FILE_PATH_MAX], temp[FILE_PATH_MAX];
    file_join(path, dir, "class_roster.txt");
    file_join(temp, dir, "class_roster.tmp");
    error = file_write_synced(temp, canonical, canonical_length);
    if (error == ESP_OK) {
        remove(path);
        if (rename(temp, path) != 0) error = ESP_FAIL;
    }
    if (error == ESP_OK) *out = *candidate;

done:
    free(candidate);
    free(canonical);
    return error;
}
