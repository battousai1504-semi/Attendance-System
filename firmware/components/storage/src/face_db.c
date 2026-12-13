#include <stdlib.h>
#include <string.h>

#include "platform/crc32.h"
#include "storage/face_db.h"

#define DB_MAGIC     0x34424446U /* "FDB4" */
#define RECORD_MARK  0xA55AU
#define VECTOR_BYTES (FACE_EMBEDDING_SIZE * sizeof(float))

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t embedding_size;
} db_header_t;

typedef struct {
    uint16_t student_id;
    uint16_t mark;
} record_header_t;

#define RECORD_BYTES (sizeof(record_header_t) + VECTOR_BYTES + sizeof(uint32_t))

static float *vector_at(const face_db_t *db, int index)
{
    return db->embeddings + (size_t)index * FACE_EMBEDDING_SIZE;
}

static uint32_t record_crc(const record_header_t *header, const float *vector)
{
    uint32_t state = crc32_update(CRC32_INIT, header, sizeof(*header));
    return crc32_final(crc32_update(state, vector, VECTOR_BYTES));
}

static bool write_record(FILE *file, uint16_t student_id, const float *vector)
{
    const record_header_t header = {.student_id = student_id, .mark = RECORD_MARK};
    const uint32_t crc = record_crc(&header, vector);
    return fwrite(&header, sizeof(header), 1, file) == 1 &&
           fwrite(vector, VECTOR_BYTES, 1, file) == 1 && fwrite(&crc, sizeof(crc), 1, file) == 1;
}

esp_err_t face_db_save(face_db_t *db)
{
    FILE *file = fopen(db->temp_path, "wb");
    if (file == NULL) return ESP_FAIL;
    const db_header_t header = {DB_MAGIC, 1, FACE_EMBEDDING_SIZE};
    bool ok = fwrite(&header, sizeof(header), 1, file) == 1;
    for (int i = 0; ok && i < db->count; i++) {
        ok = write_record(file, db->students[i], vector_at(db, i));
    }
    const bool synced = file_sync_close(file) == ESP_OK;
    if (!ok || !synced) {
        remove(db->temp_path);
        return ESP_FAIL;
    }
    /* SPIFFS cannot rename over a file; open() finishes an interrupted swap. */
    remove(db->path);
    return rename(db->temp_path, db->path) == 0 ? ESP_OK : ESP_FAIL;
}

/* Returns false when the file needs rewriting (damage or truncated tail). */
static bool load(face_db_t *db, FILE *file)
{
    db_header_t header;
    if (fread(&header, sizeof(header), 1, file) != 1 || header.magic != DB_MAGIC ||
        header.version != 1 || header.embedding_size != FACE_EMBEDDING_SIZE) {
        return false;
    }
    bool clean = true;
    while (db->count < FACE_DB_CAPACITY) {
        record_header_t record;
        uint32_t crc;
        float *vector = vector_at(db, db->count);
        const size_t got = fread(&record, 1, sizeof(record), file);
        if (got == 0) return clean;
        if (got != sizeof(record) || fread(vector, VECTOR_BYTES, 1, file) != 1 ||
            fread(&crc, sizeof(crc), 1, file) != 1) {
            return false;
        }
        if (record.mark != RECORD_MARK || !student_id_valid(record.student_id) ||
            crc != record_crc(&record, vector)) {
            clean = false;
            continue;
        }
        db->students[db->count++] = record.student_id;
    }
    return clean;
}

esp_err_t face_db_open(face_db_t *db, const char *dir)
{
    if (db == NULL || dir == NULL) return ESP_ERR_INVALID_ARG;
    memset(db, 0, sizeof(*db));
    file_join(db->path, dir, "faces.db");
    file_join(db->temp_path, dir, "faces.tmp");
    /* One large block, which the target allocates in PSRAM. */
    db->embeddings = malloc(FACE_DB_CAPACITY * VECTOR_BYTES);
    if (db->embeddings == NULL) return ESP_ERR_NO_MEM;

    FILE *file = fopen(db->path, "rb");
    if (file == NULL && rename(db->temp_path, db->path) == 0) file = fopen(db->path, "rb");
    if (file == NULL) return ESP_ERR_NOT_FOUND;
    remove(db->temp_path);
    const bool clean = load(db, file);
    fclose(file);
    return clean ? ESP_OK : face_db_save(db);
}

static void drop_from_memory(face_db_t *db, uint16_t student_id)
{
    int kept = 0;
    for (int i = 0; i < db->count; i++) {
        if (db->students[i] == student_id) continue;
        if (kept != i) {
            db->students[kept] = db->students[i];
            memcpy(vector_at(db, kept), vector_at(db, i), VECTOR_BYTES);
        }
        kept++;
    }
    db->count = kept;
}

bool face_db_append_unsaved(face_db_t *db, uint16_t student_id, const float *embedding)
{
    if (!student_id_valid(student_id) || db->count >= FACE_DB_CAPACITY) return false;
    memcpy(vector_at(db, db->count), embedding, VECTOR_BYTES);
    db->students[db->count++] = student_id;
    return true;
}

static esp_err_t append_to_file(const face_db_t *db, int first)
{
    FILE *file = fopen(db->path, "ab");
    if (file == NULL) return ESP_FAIL;
    bool ok = true;
    for (int i = first; ok && i < db->count; i++) {
        ok = write_record(file, db->students[i], vector_at(db, i));
    }
    const bool synced = file_sync_close(file) == ESP_OK;
    return ok && synced ? ESP_OK : ESP_FAIL;
}

esp_err_t face_db_put(face_db_t *db, uint16_t student_id, const float *embeddings, int count)
{
    if (db == NULL || embeddings == NULL || !student_id_valid(student_id) || count < 1 ||
        count > FACE_PHOTOS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    const bool replacing = face_db_photos(db, student_id) > 0;
    if (replacing) drop_from_memory(db, student_id);
    const int first = db->count;
    for (int i = 0; i < count; i++) {
        if (!face_db_append_unsaved(db, student_id, embeddings + i * FACE_EMBEDDING_SIZE)) {
            db->count = first;
            return ESP_ERR_NO_MEM;
        }
    }
    esp_err_t error = ESP_FAIL;
    if (!replacing && file_size(db->path) >= 0) error = append_to_file(db, first);
    /* A failed append may leave half a record behind: rewrite the file. */
    if (error != ESP_OK) error = face_db_save(db);
    if (error != ESP_OK) db->count = first;
    return error;
}

esp_err_t face_db_remove(face_db_t *db, uint16_t student_id)
{
    if (face_db_photos(db, student_id) == 0) return ESP_ERR_NOT_FOUND;
    drop_from_memory(db, student_id);
    return face_db_save(db);
}

esp_err_t face_db_clear(face_db_t *db)
{
    db->count = 0;
    return face_db_save(db);
}

int face_db_photos(const face_db_t *db, uint16_t student_id)
{
    int photos = 0;
    for (int i = 0; i < db->count; i++) photos += db->students[i] == student_id;
    return photos;
}

int face_db_student_count(const face_db_t *db)
{
    int students = 0;
    for (uint16_t id = 1; id <= STUDENT_ID_MAX; id++) students += face_db_photos(db, id) > 0;
    return students;
}

face_match_t face_db_match(const face_db_t *db, const float *embedding, float threshold,
                           uint16_t except)
{
    face_match_t best = {.student_id = 0, .similarity = 0.0f};
    for (int i = 0; i < db->count; i++) {
        if (except != 0 && db->students[i] == except) continue;
        const float *stored = vector_at(db, i);
        float similarity = 0.0f;
        for (int k = 0; k < FACE_EMBEDDING_SIZE; k++) similarity += stored[k] * embedding[k];
        if (similarity > best.similarity) {
            best.similarity = similarity;
            best.student_id = similarity > threshold ? db->students[i] : 0;
        }
    }
    return best;
}
