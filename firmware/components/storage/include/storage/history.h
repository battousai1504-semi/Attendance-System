#pragma once

/* Local attendance history, kept for diagnostics and to restore the
 * duplicate-cooldown after a reboot. It is not the upload queue.
 *
 * <dir>/attendance.csv, one event per line: event_id,timestamp,student_id,method
 * (v3 legacy lines: timestamp,student_id,method). When the file reaches
 * max_bytes it becomes attendance.previous.csv and a new file starts. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "esp_err.h"
#include "storage/file_util.h"

#define HISTORY_EVENT_ID_SIZE  48
#define HISTORY_TIMESTAMP_SIZE 24
#define HISTORY_METHOD_SIZE    16

typedef struct {
    char event_id[HISTORY_EVENT_ID_SIZE]; /* empty for legacy lines */
    char timestamp[HISTORY_TIMESTAMP_SIZE];
    uint16_t student_id;
    char method[HISTORY_METHOD_SIZE];
} history_entry_t;

/* ---- pure codec ---- */
bool history_parse_line(const char *line, history_entry_t *out);
bool history_format_line(const history_entry_t *entry, char *out, size_t out_size);

/* ---- store ---- */
typedef struct {
    char path[FILE_PATH_MAX];
    char previous_path[FILE_PATH_MAX];
    long max_bytes;
} history_t;

esp_err_t history_open(history_t *history, const char *dir, long max_bytes);
/* Appends and fsyncs one line, rotating first when the file is full. */
esp_err_t history_append(history_t *history, const history_entry_t *entry);
/* Calls visit for every parseable line, previous file first. */
void history_for_each(const history_t *history,
                      void (*visit)(const history_entry_t *entry, void *context),
                      void *context);
size_t history_count(const history_t *history);
esp_err_t history_clear(history_t *history);
