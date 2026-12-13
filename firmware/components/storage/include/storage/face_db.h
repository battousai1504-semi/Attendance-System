#pragma once

/* Enrolled faces: up to FACE_PHOTOS_MAX embeddings per student.
 *
 * <dir>/faces.db is a header followed by fixed-size, CRC-protected records
 * {student id, embedding}. New students are appended; replacing or removing
 * one rewrites the file through a synced temporary copy. A damaged record is
 * dropped on open without affecting the others.
 *
 * Embeddings are L2-normalised, so similarity is their dot product. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/file_util.h"
#include "storage/student.h"

#define FACE_EMBEDDING_SIZE 512
#define FACE_PHOTOS_MAX     3
#define FACE_DB_CAPACITY    (STUDENT_ID_MAX * FACE_PHOTOS_MAX)

typedef struct {
    char path[FILE_PATH_MAX];
    char temp_path[FILE_PATH_MAX];
    int count;
    uint16_t students[FACE_DB_CAPACITY];
    float *embeddings; /* FACE_DB_CAPACITY x FACE_EMBEDDING_SIZE, one block */
} face_db_t;

typedef struct {
    uint16_t student_id; /* 0 = no face above the threshold */
    float similarity;    /* best similarity, also when student_id is 0 */
} face_match_t;

/* Loads the store. ESP_ERR_NOT_FOUND (with an empty, usable db) when the
 * file does not exist yet. */
esp_err_t face_db_open(face_db_t *db, const char *dir);

/* Sets a student's photos (count x FACE_EMBEDDING_SIZE floats), replacing
 * any earlier ones. */
esp_err_t face_db_put(face_db_t *db, uint16_t student_id, const float *embeddings, int count);
esp_err_t face_db_remove(face_db_t *db, uint16_t student_id);
esp_err_t face_db_clear(face_db_t *db);

int face_db_photos(const face_db_t *db, uint16_t student_id);
int face_db_student_count(const face_db_t *db);

/* Best match with similarity > threshold, ignoring the student `except`
 * (0 = nobody). */
face_match_t face_db_match(const face_db_t *db, const float *embedding, float threshold,
                           uint16_t except);

/* In-memory append used by the v3 import, followed by one face_db_save(). */
bool face_db_append_unsaved(face_db_t *db, uint16_t student_id, const float *embedding);
esp_err_t face_db_save(face_db_t *db);
