#pragma once

/* stdio helpers for the SPIFFS-backed stores. Pure POSIX, so the stores run
 * unchanged against a temporary directory in host tests. */

#include <stdio.h>
#include <stddef.h>

#include "esp_err.h"

#define FILE_PATH_MAX 160

void file_join(char out[FILE_PATH_MAX], const char *dir, const char *name);

/* ESP_ERR_NOT_FOUND when the file does not exist. *length receives the
 * bytes read (at most capacity). */
esp_err_t file_read_all(const char *path, void *buffer, size_t capacity, size_t *length);

/* Writes, flushes and fsyncs a whole file. */
esp_err_t file_write_synced(const char *path, const void *data, size_t length);

/* fflush + fsync + fclose; ESP_FAIL if any step fails. */
esp_err_t file_sync_close(FILE *file);

/* Size in bytes, or -1 when missing. */
long file_size(const char *path);
