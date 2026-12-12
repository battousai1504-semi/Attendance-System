#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/text.h"
#include "storage/identity.h"

#define IDENTITY_NAMESPACE "student_db"
#define ENROLLMENT_KEY     "enroll_done"

static void make_key(uint16_t face_id, char key[8])
{
    snprintf(key, 8, "s%03u", (unsigned)face_id);
}

static bool id_in_range(uint16_t id)
{
    return id >= 1 && id <= IDENTITY_MAX;
}

/* ---- pure codec ---- */

bool identity_encode(const identity_t *identity, char *out, size_t out_size)
{
    if (identity == NULL || out == NULL || !id_in_range(identity->student_id) ||
        !text_is_record_field(identity->name) ||
        strlen(identity->name) >= IDENTITY_NAME_SIZE ||
        strlen(identity->class_name) >= IDENTITY_CLASS_SIZE ||
        strchr(identity->class_name, '|') != NULL) {
        return false;
    }
    const int written = snprintf(out, out_size, "%s|%s|%u", identity->name,
                                 identity->class_name, (unsigned)identity->student_id);
    return written > 0 && (size_t)written < out_size;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Early v3 builds stored the form value without URL-decoding it. Same rule
 * as v3: replace valid %XX escapes only ('+' is kept). */
static void decode_percent_escapes(char *value)
{
    char *read = value;
    char *write = value;
    while (*read != '\0') {
        if (read[0] == '%' && read[1] != '\0' && read[2] != '\0') {
            const int high = hex_digit(read[1]);
            const int low = hex_digit(read[2]);
            if (high >= 0 && low >= 0) {
                *write++ = (char)((high << 4) | low);
                read += 3;
                continue;
            }
        }
        *write++ = *read++;
    }
    *write = '\0';
}

bool identity_decode(uint16_t face_id, const char *value, identity_t *out)
{
    if (value == NULL || out == NULL || !id_in_range(face_id) ||
        strlen(value) >= IDENTITY_VALUE_SIZE) {
        return false;
    }
    char copy[IDENTITY_VALUE_SIZE];
    strcpy(copy, value);
    decode_percent_escapes(copy);

    identity_t identity = {.face_id = face_id, .student_id = face_id};
    char *class_start = strchr(copy, '|');
    char *id_start = class_start != NULL ? strchr(class_start + 1, '|') : NULL;
    if (id_start != NULL) {
        char *end = NULL;
        const unsigned long student_id = strtoul(id_start + 1, &end, 10);
        if (end == id_start + 1 || *end != '\0' || student_id > IDENTITY_MAX ||
            student_id == 0) {
            return false;
        }
        identity.student_id = (uint16_t)student_id;
        *id_start = '\0';
    }
    if (class_start != NULL) *class_start = '\0';
    if (copy[0] == '\0' || strlen(copy) >= sizeof(identity.name)) return false;
    strcpy(identity.name, copy);
    if (class_start != NULL) {
        if (strlen(class_start + 1) >= sizeof(identity.class_name)) return false;
        strcpy(identity.class_name, class_start + 1);
    }
    *out = identity;
    return true;
}

/* ---- store ---- */

esp_err_t identity_get(const kv_t *kv, uint16_t face_id, identity_t *out)
{
    if (kv == NULL || out == NULL || !id_in_range(face_id)) return ESP_ERR_INVALID_ARG;
    char key[8];
    char value[IDENTITY_VALUE_SIZE];
    size_t size = sizeof(value);
    make_key(face_id, key);
    const esp_err_t error = kv->get_str(kv->context, IDENTITY_NAMESPACE, key, value, &size);
    if (error != ESP_OK) return error;
    return identity_decode(face_id, value, out) ? ESP_OK : ESP_ERR_INVALID_STATE;
}

esp_err_t identity_put(const kv_t *kv, const identity_t *identity)
{
    if (kv == NULL || identity == NULL || !id_in_range(identity->face_id)) {
        return ESP_ERR_INVALID_ARG;
    }
    char key[8];
    char value[IDENTITY_VALUE_SIZE];
    if (!identity_encode(identity, value, sizeof(value))) return ESP_ERR_INVALID_ARG;
    make_key(identity->face_id, key);
    return kv->set_str(kv->context, IDENTITY_NAMESPACE, key, value);
}

esp_err_t identity_remove(const kv_t *kv, uint16_t face_id)
{
    if (kv == NULL || !id_in_range(face_id)) return ESP_ERR_INVALID_ARG;
    char key[8];
    make_key(face_id, key);
    return kv->erase_key(kv->context, IDENTITY_NAMESPACE, key);
}

esp_err_t identity_clear_all(const kv_t *kv)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->erase_all(kv->context, IDENTITY_NAMESPACE);
}

int identity_count(const kv_t *kv)
{
    if (kv == NULL) return 0;
    int count = 0;
    for (uint16_t face = 1; face <= IDENTITY_MAX; face++) {
        identity_t identity;
        if (identity_get(kv, face, &identity) == ESP_OK) count++;
    }
    return count;
}

esp_err_t identity_find_student(const kv_t *kv, uint16_t student_id, uint16_t *face_id)
{
    if (kv == NULL || !id_in_range(student_id)) return ESP_ERR_INVALID_ARG;
    for (uint16_t face = 1; face <= IDENTITY_MAX; face++) {
        identity_t identity;
        if (identity_get(kv, face, &identity) == ESP_OK &&
            identity.student_id == student_id) {
            if (face_id != NULL) *face_id = face;
            return ESP_OK;
        }
    }
    return ESP_ERR_NOT_FOUND;
}

bool identity_enrollment_complete(const kv_t *kv)
{
    uint8_t complete = 0;
    return kv != NULL &&
           kv->get_u8(kv->context, IDENTITY_NAMESPACE, ENROLLMENT_KEY, &complete) == ESP_OK &&
           complete == 1;
}

esp_err_t identity_set_enrollment_complete(const kv_t *kv, bool complete)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->set_u8(kv->context, IDENTITY_NAMESPACE, ENROLLMENT_KEY, complete ? 1 : 0);
}
