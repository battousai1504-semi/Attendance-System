#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/text.h"
#include "storage/v3_import.h"

#define V3_NAMESPACE "student_db"

/* v3's first builds stored the raw form value. Same rule as v3: replace
 * valid %XX escapes only ('+' is kept). */
static void decode_percent_escapes(char *value)
{
    char *write = value;
    for (const char *read = value; *read != '\0';) {
        char byte[2];
        if (read[0] == '%' && read[1] != '\0' && read[2] != '\0' &&
            text_url_decode(read, 3, byte, sizeof(byte))) {
            *write++ = byte[0];
            read += 3;
        } else {
            *write++ = *read++;
        }
    }
    *write = '\0';
}

bool v3_identity_decode(uint16_t face_number, const char *value, student_t *out)
{
    char copy[STUDENT_NAME_SIZE + STUDENT_CLASS_SIZE + 8];
    if (value == NULL || strlen(value) >= sizeof(copy)) return false;
    strcpy(copy, value);
    decode_percent_escapes(copy);

    student_t student = {.id = face_number};
    char *class_name = strchr(copy, '|');
    char *id = class_name != NULL ? strchr(class_name + 1, '|') : NULL;
    if (id != NULL) {
        char *end = NULL;
        const unsigned long parsed = strtoul(id + 1, &end, 10);
        if (end == id + 1 || *end != '\0' || parsed > STUDENT_ID_MAX) return false;
        student.id = (uint16_t)parsed;
        *id = '\0';
    }
    if (class_name != NULL) *class_name++ = '\0';
    if (!student_id_valid(student.id) || copy[0] == '\0' || strlen(copy) >= STUDENT_NAME_SIZE ||
        (class_name != NULL && strlen(class_name) >= STUDENT_CLASS_SIZE)) {
        return false;
    }
    strcpy(student.name, copy);
    strcpy(student.class_name, class_name != NULL && class_name[0] != '\0' ? class_name : "-");
    *out = student;
    return true;
}

static bool student_of_face(const kv_t *kv, uint16_t face_number, student_t *out)
{
    char key[8];
    char value[STUDENT_NAME_SIZE + STUDENT_CLASS_SIZE + 8];
    size_t size = sizeof(value);
    snprintf(key, sizeof(key), "s%03u", (unsigned)face_number);
    return kv->get_str(kv->context, V3_NAMESPACE, key, value, &size) == ESP_OK &&
           v3_identity_decode(face_number, value, out);
}

int v3_import_faces(const char *v3_path, const kv_t *kv, face_db_t *db, roster_t *roster,
                    bool *roster_changed)
{
    *roster_changed = false;
    FILE *file = fopen(v3_path, "rb");
    if (file == NULL) return 0;
    struct {
        uint16_t total;
        uint16_t valid;
        uint16_t embedding_size;
    } meta;
    float *embedding = malloc(FACE_EMBEDDING_SIZE * sizeof(float));
    int imported = 0;
    if (embedding != NULL && fread(&meta, sizeof(meta), 1, file) == 1 &&
        meta.embedding_size == FACE_EMBEDDING_SIZE) {
        uint16_t face_number = 0;
        for (uint16_t i = 0; i < meta.total; i++) {
            uint16_t id;
            student_t student;
            if (fread(&id, sizeof(id), 1, file) != 1 ||
                fread(embedding, sizeof(float), FACE_EMBEDDING_SIZE, file) !=
                    FACE_EMBEDDING_SIZE) {
                break;
            }
            if (id == 0) continue; /* deleted in v3 */
            face_number++;
            if (!student_of_face(kv, face_number, &student) ||
                !face_db_append_unsaved(db, student.id, embedding)) {
                continue;
            }
            imported++;
            if (roster_add(roster, &student)) *roster_changed = true;
        }
    }
    free(embedding);
    fclose(file);
    if (imported > 0 && face_db_save(db) != ESP_OK) return 0;
    return imported;
}

void v3_erase_faces(const char *v3_path, const kv_t *kv)
{
    for (uint16_t face = 1; face <= STUDENT_ID_MAX; face++) {
        char key[8];
        snprintf(key, sizeof(key), "s%03u", (unsigned)face);
        kv->erase_key(kv->context, V3_NAMESPACE, key);
    }
    remove(v3_path);
}
