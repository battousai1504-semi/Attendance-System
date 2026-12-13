#pragma once

/* The class list loaded by the installer before handover. Its STT is the
 * permanent student id (see student.h).
 *
 * Text format, UTF-8, one student per line, '#' starts a comment:
 *     STT|Họ và tên|Lớp
 * Stored as <dir>/class_roster.txt. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/student.h"

#define ROSTER_MAX_BYTES 8192

typedef struct {
    uint16_t count;
    student_t entries[STUDENT_ID_MAX]; /* sorted by id */
} roster_t;

typedef enum {
    ROSTER_OK = 0,
    ROSTER_ERR_FORMAT,
    ROSTER_ERR_ID,
    ROSTER_ERR_DUPLICATE,
    ROSTER_ERR_NAME,
    ROSTER_ERR_CLASS,
    ROSTER_ERR_EMPTY,
} roster_error_t;

/* ---- pure codec ---- */
/* error_line (1-based) is set on failure; out is left empty. */
roster_error_t roster_parse(const char *text, size_t length, roster_t *out, size_t *error_line);
/* Canonical text; returns the length needed excluding NUL (complete when
 * smaller than out_size). */
size_t roster_serialize(const roster_t *roster, char *out, size_t out_size);
const student_t *roster_find(const roster_t *roster, uint16_t id);
/* Inserts a student whose id is not listed yet; false when it already is. */
bool roster_add(roster_t *roster, const student_t *student);
const char *roster_error_code(roster_error_t error);

/* ---- store ---- */
/* ESP_ERR_NOT_FOUND when no roster has been loaded (manual-entry mode). */
esp_err_t roster_load(const char *dir, roster_t *out);
/* Durably replaces the stored roster. */
esp_err_t roster_save(const char *dir, const roster_t *roster);
