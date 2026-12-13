#include <stdlib.h>
#include <string.h>

#include "esp_log.h"

#include "setup/classroom.h"
#include "storage/v3_import.h"

static const char *TAG = "classroom";

static void lock(classroom_t *room) { pthread_mutex_lock(&room->lock); }
static void unlock(classroom_t *room) { pthread_mutex_unlock(&room->lock); }

esp_err_t classroom_open(classroom_t *room, const char *dir, const char *v3_path, const kv_t *kv)
{
    memset(room, 0, sizeof(*room));
    room->dir = dir;
    room->v3_path = v3_path;
    room->kv = kv;
    if (pthread_mutex_init(&room->lock, NULL) != 0) return ESP_ERR_NO_MEM;
    const esp_err_t roster = roster_load(dir, &room->roster);
    if (roster != ESP_OK && roster != ESP_ERR_NOT_FOUND) {
        ESP_LOGE(TAG, "Class list unreadable: %s", esp_err_to_name(roster));
    }
    esp_err_t error = face_db_open(&room->faces, dir);
    if (error == ESP_ERR_NOT_FOUND) {
        bool roster_changed = false;
        const int imported =
            v3_import_faces(v3_path, kv, &room->faces, &room->roster, &roster_changed);
        if (imported > 0) ESP_LOGI(TAG, "Imported %d faces from v3", imported);
        error = imported > 0 ? ESP_OK : face_db_save(&room->faces);
        if (roster_changed) roster_save(dir, &room->roster);
    }
    return error;
}

classroom_counts_t classroom_counts(classroom_t *room)
{
    lock(room);
    const classroom_counts_t counts = {.students = room->roster.count,
                                       .enrolled = face_db_student_count(&room->faces)};
    unlock(room);
    return counts;
}

bool classroom_student(classroom_t *room, uint16_t id, student_t *out)
{
    lock(room);
    const student_t *student = roster_find(&room->roster, id);
    if (student != NULL) *out = *student;
    unlock(room);
    return student != NULL;
}

face_match_t classroom_match(classroom_t *room, const float *embedding, float threshold,
                             uint16_t except)
{
    lock(room);
    const face_match_t match = face_db_match(&room->faces, embedding, threshold, except);
    unlock(room);
    return match;
}

esp_err_t classroom_enroll(classroom_t *room, uint16_t id, const float *embeddings, int photos)
{
    lock(room);
    const esp_err_t error = roster_find(&room->roster, id) == NULL
                                ? ESP_ERR_NOT_FOUND
                                : face_db_put(&room->faces, id, embeddings, photos);
    unlock(room);
    return error;
}

esp_err_t classroom_forget(classroom_t *room, uint16_t id)
{
    lock(room);
    const esp_err_t error = face_db_remove(&room->faces, id);
    unlock(room);
    return error;
}

esp_err_t classroom_forget_all(classroom_t *room)
{
    lock(room);
    const esp_err_t error = face_db_clear(&room->faces);
    if (error == ESP_OK) v3_erase_faces(room->v3_path, room->kv);
    unlock(room);
    return error;
}

/* First enrolled student the new list would drop or rename, or 0. */
static uint16_t find_conflict(const classroom_t *room, const roster_t *next)
{
    for (uint16_t id = 1; id <= STUDENT_ID_MAX; id++) {
        if (face_db_photos(&room->faces, id) == 0) continue;
        const student_t *before = roster_find(&room->roster, id);
        const student_t *after = roster_find(next, id);
        if (after == NULL || (before != NULL && strcmp(before->name, after->name) != 0)) return id;
    }
    return 0;
}

roster_update_t classroom_set_roster(classroom_t *room, const char *text, size_t length,
                                     roster_error_t *parse_error, size_t *line)
{
    roster_t *next = malloc(sizeof(*next));
    if (next == NULL) return ROSTER_UPDATE_NOT_SAVED;
    roster_update_t result = ROSTER_UPDATE_OK;
    *parse_error = roster_parse(text, length, next, line);
    if (*parse_error != ROSTER_OK) {
        result = ROSTER_UPDATE_INVALID;
    } else {
        lock(room);
        const uint16_t conflict = find_conflict(room, next);
        if (conflict != 0) {
            *line = conflict;
            result = ROSTER_UPDATE_CONFLICT;
        } else if (roster_save(room->dir, next) != ESP_OK) {
            result = ROSTER_UPDATE_NOT_SAVED;
        } else {
            room->roster = *next;
        }
        unlock(room);
    }
    free(next);
    return result;
}

void classroom_for_each(classroom_t *room,
                        void (*visit)(const student_t *student, int photos, void *context),
                        void *context)
{
    lock(room);
    for (uint16_t i = 0; i < room->roster.count; i++) {
        const student_t *student = &room->roster.entries[i];
        visit(student, face_db_photos(&room->faces, student->id), context);
    }
    unlock(room);
}
