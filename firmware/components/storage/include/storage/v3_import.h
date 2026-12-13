#pragma once

/* One-time import of faces enrolled by v3 firmware.
 *
 * v3 kept embeddings in an ESP-DL database file (opened with the data
 * directory itself as its path) and the student of each face in NVS
 * "student_db", key "s%03u", value "name|class|student_id" (older:
 * "name|class", student id = face number). The face number is the position
 * among the valid embeddings, not the id stored in the file. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/face_db.h"
#include "storage/kv.h"
#include "storage/roster.h"

bool v3_identity_decode(uint16_t face_number, const char *value, student_t *out);

/* Adds every v3 face that has a student record to db (saving it) and adds
 * missing students to roster (the caller saves it when *roster_changed).
 * Returns the number of faces imported; 0 when there is nothing to import. */
int v3_import_faces(const char *v3_path, const kv_t *kv, face_db_t *db, roster_t *roster,
                    bool *roster_changed);

/* Deletes the v3 copies; used when the school erases all faces. */
void v3_erase_faces(const char *v3_path, const kv_t *kv);
