#pragma once

/* Maps each enrolled face (the face engine's 1-based index) to a student.
 *
 * student_id is the STT in the class list: the ID used on the Sheet and
 * for the SD greeting /mp3/<1000 + student_id>.mp3. It differs from
 * face_id when students are enrolled out of order.
 *
 * Stored in NVS "student_db", key "s%03u" (face id), value
 * "name|class|student_id". v3 records without the third field mean
 * student_id == face_id. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/kv.h"

#define IDENTITY_MAX       50 /* faces and STT values, also the SD greeting range */
#define IDENTITY_NAME_SIZE 48
#define IDENTITY_CLASS_SIZE 16
#define IDENTITY_VALUE_SIZE (IDENTITY_NAME_SIZE + IDENTITY_CLASS_SIZE + 8)

typedef struct {
    uint16_t face_id;
    uint16_t student_id;
    char name[IDENTITY_NAME_SIZE];
    char class_name[IDENTITY_CLASS_SIZE];
} identity_t;

/* ---- pure codec ---- */
bool identity_encode(const identity_t *identity, char *out, size_t out_size);
bool identity_decode(uint16_t face_id, const char *value, identity_t *out);

/* ---- store ---- */
esp_err_t identity_get(const kv_t *kv, uint16_t face_id, identity_t *out);
esp_err_t identity_put(const kv_t *kv, const identity_t *identity);
esp_err_t identity_remove(const kv_t *kv, uint16_t face_id);
/* Erases every identity and the enrollment-complete flag. */
esp_err_t identity_clear_all(const kv_t *kv);
int identity_count(const kv_t *kv);
/* ESP_ERR_NOT_FOUND when no face is enrolled for that STT. */
esp_err_t identity_find_student(const kv_t *kv, uint16_t student_id, uint16_t *face_id);

/* The teacher finished an enrollment session (portal "Done"). */
bool identity_enrollment_complete(const kv_t *kv);
esp_err_t identity_set_enrollment_complete(const kv_t *kv, bool complete);
