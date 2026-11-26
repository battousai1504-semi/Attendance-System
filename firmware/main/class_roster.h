#pragma once

/*
 * class_roster — the class list preloaded by the installer before handover.
 *
 * Stored on SPIFFS beside the face database. When a roster exists, the
 * enrollment portal only enrolls faces against it, so every attendance event,
 * Sheet row and DFPlayer greeting uses the list's STT as the Student ID.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "class_roster_codec.h"

/* Loads the stored roster. A missing file means "no roster" (legacy mode). */
esp_err_t class_roster_init(void);

int class_roster_count(void);
bool class_roster_get(uint16_t id, class_roster_entry_t *out);
/* Copies entry at position index (0-based, sorted by STT). */
bool class_roster_get_at(int index, class_roster_entry_t *out);

/* Validates and durably replaces the roster. On a parse failure the stored
 * roster is unchanged and parse_error/error_line describe the problem. */
esp_err_t class_roster_replace(const char *text, size_t length,
                               class_roster_error_t *parse_error,
                               size_t *error_line);
