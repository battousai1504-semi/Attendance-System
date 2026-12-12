#include <stdio.h>
#include <string.h>

#include "storage/history.h"

#define LINE_MAX_BYTES 160

/* ---- pure codec ---- */

bool history_parse_line(const char *line, history_entry_t *out)
{
    if (line == NULL || out == NULL) return false;
    history_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    unsigned int id = 0;
    char first[HISTORY_EVENT_ID_SIZE] = {0};
    char second[HISTORY_TIMESTAMP_SIZE] = {0};
    if (sscanf(line, "%47[^,],%23[^,],%u,%15[^\r\n]", first, second, &id, entry.method) == 4) {
        snprintf(entry.event_id, sizeof(entry.event_id), "%s", first);
        snprintf(entry.timestamp, sizeof(entry.timestamp), "%s", second);
    } else if (sscanf(line, "%23[^,],%u,%15[^\r\n]", second, &id, entry.method) == 3) {
        snprintf(entry.timestamp, sizeof(entry.timestamp), "%s", second);
    } else {
        return false;
    }
    if (id == 0 || id > UINT16_MAX || entry.timestamp[0] == '\0') return false;
    entry.student_id = (uint16_t)id;
    *out = entry;
    return true;
}

bool history_format_line(const history_entry_t *entry, char *out, size_t out_size)
{
    if (entry == NULL || out == NULL || entry->event_id[0] == '\0' ||
        entry->student_id == 0 || strchr(entry->event_id, ',') != NULL ||
        strchr(entry->method, ',') != NULL) {
        return false;
    }
    const int written = snprintf(out, out_size, "%s,%s,%u,%s\n", entry->event_id,
                                 entry->timestamp, (unsigned)entry->student_id, entry->method);
    return written > 0 && (size_t)written < out_size;
}

/* ---- store ---- */

esp_err_t history_open(history_t *history, const char *dir, long max_bytes)
{
    if (history == NULL || dir == NULL || max_bytes <= 0) return ESP_ERR_INVALID_ARG;
    memset(history, 0, sizeof(*history));
    file_join(history->path, dir, "attendance.csv");
    file_join(history->previous_path, dir, "attendance.previous.csv");
    history->max_bytes = max_bytes;
    FILE *file = fopen(history->path, "a");
    if (file == NULL) return ESP_FAIL;
    fclose(file);
    return ESP_OK;
}

static esp_err_t rotate_if_full(const history_t *history)
{
    if (file_size(history->path) < history->max_bytes) return ESP_OK;
    remove(history->previous_path);
    return rename(history->path, history->previous_path) == 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t history_append(history_t *history, const history_entry_t *entry)
{
    if (history == NULL) return ESP_ERR_INVALID_ARG;
    char line[LINE_MAX_BYTES];
    if (!history_format_line(entry, line, sizeof(line))) return ESP_ERR_INVALID_ARG;
    esp_err_t error = rotate_if_full(history);
    if (error != ESP_OK) return error;
    FILE *file = fopen(history->path, "a");
    if (file == NULL) return ESP_FAIL;
    if (fputs(line, file) < 0) {
        fclose(file);
        return ESP_FAIL;
    }
    return file_sync_close(file);
}

static void visit_file(const char *path,
                       void (*visit)(const history_entry_t *, void *), void *context)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) return;
    char line[LINE_MAX_BYTES];
    history_entry_t entry;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (history_parse_line(line, &entry)) visit(&entry, context);
    }
    fclose(file);
}

void history_for_each(const history_t *history,
                      void (*visit)(const history_entry_t *entry, void *context),
                      void *context)
{
    if (history == NULL || visit == NULL) return;
    visit_file(history->previous_path, visit, context);
    visit_file(history->path, visit, context);
}

static void count_entry(const history_entry_t *entry, void *context)
{
    (void)entry;
    (*(size_t *)context)++;
}

size_t history_count(const history_t *history)
{
    size_t count = 0;
    if (history == NULL) return 0;
    visit_file(history->path, count_entry, &count);
    return count;
}

esp_err_t history_clear(history_t *history)
{
    if (history == NULL) return ESP_ERR_INVALID_ARG;
    FILE *file = fopen(history->path, "w");
    if (file == NULL) return ESP_FAIL;
    fclose(file);
    remove(history->previous_path);
    return ESP_OK;
}
