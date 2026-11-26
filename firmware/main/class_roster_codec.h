#pragma once

/*
 * class_roster_codec — pure parser/serializer for the preloaded class list.
 *
 * The class list's STT is the permanent Student ID everywhere: robot
 * attendance events, the Google Sheet Students roster and the DFPlayer
 * greeting /mp3/<1000+STT>.mp3. Face-engine IDs stay internal.
 *
 * Text format (UTF-8, one student per line, '#' starts a comment line):
 *     STT|Họ và tên|Lớp
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "student_db.h"

#define CLASS_ROSTER_MAX_ID STUDENT_MAX_COUNT

typedef struct {
    uint16_t id;
    char name[STUDENT_NAME_MAX];
    char class_name[STUDENT_CLASS_MAX];
} class_roster_entry_t;

typedef struct {
    uint16_t count;
    class_roster_entry_t entries[CLASS_ROSTER_MAX_ID]; /* sorted by id */
} class_roster_t;

typedef enum {
    CLASS_ROSTER_OK = 0,
    CLASS_ROSTER_ERR_FORMAT,
    CLASS_ROSTER_ERR_ID,
    CLASS_ROSTER_ERR_DUPLICATE,
    CLASS_ROSTER_ERR_NAME,
    CLASS_ROSTER_ERR_CLASS,
    CLASS_ROSTER_ERR_EMPTY,
} class_roster_error_t;

/* Parses the whole text into out. error_line (1-based) is set on failure. */
class_roster_error_t class_roster_parse(const char *text, size_t length,
                                        class_roster_t *out,
                                        size_t *error_line);

/* Writes canonical text. Returns the length needed excluding NUL; the output
 * is complete only when the return value is smaller than out_size. */
size_t class_roster_serialize(const class_roster_t *roster, char *out,
                              size_t out_size);

const class_roster_entry_t *class_roster_find(const class_roster_t *roster,
                                              uint16_t id);

/* Stable machine-readable code for API responses. */
const char *class_roster_error_code(class_roster_error_t error);

/* True for printable UTF-8 without '|' and control characters. */
bool class_roster_text_field_valid(const char *value);
