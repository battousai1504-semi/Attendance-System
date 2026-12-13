#pragma once

/* The class list together with the enrolled faces, shared by the
 * recognition loop and the setup page. Every function is thread-safe. */

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/face_db.h"
#include "storage/kv.h"
#include "storage/roster.h"
#include "storage/student.h"

typedef struct {
    pthread_mutex_t lock;
    const char *dir;
    const char *v3_path;
    const kv_t *kv;
    roster_t roster;
    face_db_t faces;
} classroom_t;

/* Loads the class list and faces, importing v3 faces on the first v4 boot.
 * Strings and kv must outlive the classroom. */
esp_err_t classroom_open(classroom_t *room, const char *dir, const char *v3_path, const kv_t *kv);

typedef struct {
    int students;
    int enrolled; /* listed or not, with at least one photo */
} classroom_counts_t;
classroom_counts_t classroom_counts(classroom_t *room);

bool classroom_student(classroom_t *room, uint16_t id, student_t *out);
face_match_t classroom_match(classroom_t *room, const float *embedding, float threshold,
                             uint16_t except);

esp_err_t classroom_enroll(classroom_t *room, uint16_t id, const float *embeddings, int photos);
esp_err_t classroom_forget(classroom_t *room, uint16_t id);
/* Erases every face, including the v3 copies. The class list stays. */
esp_err_t classroom_forget_all(classroom_t *room);

typedef enum {
    ROSTER_UPDATE_OK,
    ROSTER_UPDATE_INVALID,  /* parse_error / line explain */
    ROSTER_UPDATE_CONFLICT, /* line = STT that is enrolled but missing or renamed */
    ROSTER_UPDATE_NOT_SAVED,
} roster_update_t;

/* Replaces the class list. Students may be added at any time, but an
 * enrolled student must keep their STT and name, so a face can never
 * silently become somebody else. */
roster_update_t classroom_set_roster(classroom_t *room, const char *text, size_t length,
                                     roster_error_t *parse_error, size_t *line);

/* Calls visit for each listed student in STT order, with the photo count. */
void classroom_for_each(classroom_t *room,
                        void (*visit)(const student_t *student, int photos, void *context),
                        void *context);
