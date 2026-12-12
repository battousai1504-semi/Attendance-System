#pragma once

/* The class list loaded by the installer before handover. Its STT is the
 * permanent Student ID (see identity.h).
 *
 * Text format, UTF-8, one student per line, '#' starts a comment:
 *     STT|Họ và tên|Lớp
 * Stored as <dir>/class_roster.txt. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/identity.h"

#define ROSTER_MAX_BYTES 8192

typedef struct {
    uint16_t id;
    char name[IDENTITY_NAME_SIZE];
    char class_name[IDENTITY_CLASS_SIZE];
} roster_entry_t;

typedef struct {
    uint16_t count;
    roster_entry_t entries[IDENTITY_MAX]; /* sorted by id */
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
const roster_entry_t *roster_find(const roster_t *roster, uint16_t id);
const char *roster_error_code(roster_error_t error);

/* ---- store ---- */
/* ESP_ERR_NOT_FOUND when no roster has been loaded (manual-entry mode). */
esp_err_t roster_load(const char *dir, roster_t *out);
/* Validates, then durably replaces the stored roster. On a parse error
 * returns ESP_ERR_INVALID_ARG with parse_error/error_line set and leaves
 * the stored roster unchanged. */
esp_err_t roster_replace(const char *dir, const char *text, size_t length,
                         roster_t *out, roster_error_t *parse_error, size_t *error_line);
