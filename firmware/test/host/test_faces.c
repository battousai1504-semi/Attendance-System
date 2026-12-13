#include <math.h>
#include <stdlib.h>

#include "harness.h"
#include "setup/classroom.h"
#include "storage/face_db.h"
#include "storage/settings.h"
#include "storage/v3_import.h"

/* Unit vector with a 1 at `axis`, tilted towards axis 500 by `tilt`. */
static void face(float *out, int axis, float tilt)
{
    memset(out, 0, FACE_EMBEDDING_SIZE * sizeof(float));
    out[axis] = sqrtf(1.0f - tilt * tilt);
    out[500] = tilt;
}

static void write_v3_file(const char *path, int total, const bool *deleted)
{
    uint16_t valid = 0;
    for (int i = 0; i < total; i++) valid += !deleted[i];
    const uint16_t meta[3] = {(uint16_t)total, valid, FACE_EMBEDDING_SIZE};
    FILE *file = fopen(path, "wb");
    fwrite(meta, sizeof(meta), 1, file);
    for (int i = 0; i < total; i++) {
        const uint16_t id = deleted[i] ? 0 : (uint16_t)(i + 1);
        float vector[FACE_EMBEDDING_SIZE];
        face(vector, 100 + i, 0);
        fwrite(&id, sizeof(id), 1, file);
        fwrite(vector, sizeof(vector), 1, file);
    }
    fclose(file);
}

static void test_store(void)
{
    const char *dir = test_temp_dir();
    static face_db_t db;
    float photos[3 * FACE_EMBEDDING_SIZE], probe[FACE_EMBEDDING_SIZE];
    CHECK_INT(face_db_open(&db, dir), ESP_ERR_NOT_FOUND);

    for (int i = 0; i < 3; i++) face(photos + i * FACE_EMBEDDING_SIZE, 1 + i, 0);
    CHECK_INT(face_db_put(&db, 7, photos, 3), ESP_OK);
    face(photos, 10, 0);
    CHECK_INT(face_db_put(&db, 8, photos, 1), ESP_OK);
    CHECK_INT(face_db_photos(&db, 7), 3);
    CHECK_INT(face_db_student_count(&db), 2);

    face(probe, 3, 0.5f); /* resembles the third photo of student 7 */
    face_match_t match = face_db_match(&db, probe, 0.46f, 0);
    CHECK_INT(match.student_id, 7);
    CHECK(match.similarity > 0.86f && match.similarity < 0.87f);
    CHECK_INT(face_db_match(&db, probe, 0.46f, 7).student_id, 0);
    CHECK_INT(face_db_match(&db, probe, 0.9f, 0).student_id, 0);

    /* Removing the first student must not move the second one. */
    CHECK_INT(face_db_remove(&db, 7), ESP_OK);
    face(probe, 10, 0);
    CHECK_INT(face_db_match(&db, probe, 0.46f, 0).student_id, 8);
    free(db.embeddings);
    CHECK_INT(face_db_open(&db, dir), ESP_OK);
    CHECK_INT(db.count, 1);
    CHECK_INT(face_db_match(&db, probe, 0.46f, 0).student_id, 8);

    /* Retake replaces; damage to one record keeps the others. */
    face(photos, 20, 0);
    CHECK_INT(face_db_put(&db, 8, photos, 1), ESP_OK);
    CHECK_INT(face_db_photos(&db, 8), 1);
    face(photos, 30, 0);
    CHECK_INT(face_db_put(&db, 9, photos, 1), ESP_OK);
    FILE *file = fopen(db.path, "rb+");
    fseek(file, 8 + 100, SEEK_SET); /* inside student 8 */
    fputc(0x55, file);
    fseek(file, 0, SEEK_END);
    fputs("half a record", file); /* power loss while appending */
    fclose(file);
    free(db.embeddings);
    CHECK_INT(face_db_open(&db, dir), ESP_OK);
    CHECK_INT(face_db_photos(&db, 8), 0);
    CHECK_INT(face_db_photos(&db, 9), 1);
    CHECK_INT(face_db_put(&db, 10, photos, 1), ESP_OK); /* appends cleanly again */
    free(db.embeddings);

    /* Power loss between removing the old file and the rename. */
    char swapped[FILE_PATH_MAX];
    file_join(swapped, dir, "faces.tmp");
    CHECK_INT(rename(db.path, swapped), 0);
    CHECK_INT(face_db_open(&db, dir), ESP_OK);
    CHECK_INT(db.count, 2);
    CHECK_INT(face_db_put(&db, 0, photos, 1), ESP_ERR_INVALID_ARG);
    CHECK_INT(face_db_put(&db, 1, photos, 4), ESP_ERR_INVALID_ARG);
    free(db.embeddings);
}

static void test_import(void)
{
    /* Four faces enrolled on v3, the second undone and re-taken, so file ids
     * 1,(2),3,4 are face numbers 1,2,3. */
    const char *dir = test_temp_dir();
    char v3_path[FILE_PATH_MAX];
    file_join(v3_path, dir, "v3faces");
    write_v3_file(v3_path, 4, (const bool[]){false, true, false, false});
    kv_fake_reset();
    const kv_t *kv = kv_fake();
    kv->set_str(kv->context, "student_db", "s001", "TEST Chi|TEST|3");
    kv->set_str(kv->context, "student_db", "s002", "TEST An|TEST|1");
    kv->set_str(kv->context, "student_db", "s003", "Cu Ky"); /* oldest format */
    const char *list = "1|TEST An|TEST\n2|TEST Bình|TEST\n";
    roster_t roster;
    CHECK_INT(roster_parse(list, strlen(list), &roster, NULL), ROSTER_OK);
    CHECK_INT(roster_save(dir, &roster), ESP_OK);

    static classroom_t room;
    CHECK_INT(classroom_open(&room, dir, v3_path, kv), ESP_OK);
    float probe[FACE_EMBEDDING_SIZE];
    face(probe, 100, 0);
    CHECK_INT(classroom_match(&room, probe, 0.46f, 0).student_id, 3);
    face(probe, 102, 0); /* third file entry = face number 2 = student 1 */
    CHECK_INT(classroom_match(&room, probe, 0.46f, 0).student_id, 1);
    CHECK_INT(classroom_counts(&room).enrolled, 2); /* student 3 was enrolled twice */
    student_t student;
    CHECK(classroom_student(&room, 3, &student)); /* added to the class list */
    CHECK_STR(student.name, "TEST Chi");
    free(room.faces.embeddings);
    CHECK_INT(classroom_open(&room, dir, v3_path, kv), ESP_OK); /* not imported twice */
    CHECK_INT(room.faces.count, 3);

    /* Erasing also removes the v3 copies, so they never come back. */
    CHECK_INT(classroom_forget_all(&room), ESP_OK);
    CHECK_INT(file_size(v3_path), -1);
    free(room.faces.embeddings);
    CHECK_INT(classroom_open(&room, dir, v3_path, kv), ESP_OK);
    CHECK_INT(room.faces.count, 0);

    CHECK(v3_identity_decode(5, "Nguyen%20Van+A|", &student));
    CHECK_STR(student.name, "Nguyen Van+A");
    CHECK_STR(student.class_name, "-");
    CHECK_INT(student.id, 5);
    CHECK(!v3_identity_decode(1, "A|5A1|0", &student));
    CHECK(!v3_identity_decode(1, "A|5A1|51", &student));
    CHECK(!v3_identity_decode(1, "A|5A1|x", &student));
    CHECK(!v3_identity_decode(1, "|5A1|3", &student));

    /* Class list changes while students are enrolled. */
    roster_error_t parse_error;
    size_t line;
#define SET(text) classroom_set_roster(&room, text, strlen(text), &parse_error, &line)
    CHECK_INT(SET("1|An|5A1\n2|Bình|5A1\n"), ROSTER_UPDATE_OK);
    CHECK_INT(classroom_enroll(&room, 2, probe, 1), ESP_OK);
    CHECK_INT(classroom_enroll(&room, 9, probe, 1), ESP_ERR_NOT_FOUND);
    CHECK_INT(SET("1|An|5A1\n2|Bình|5A1\n3|Chi mới|5A1\n"), ROSTER_UPDATE_OK);
    CHECK_INT(SET("1|Khác|5A1\n2|Bình|5A2\n"), ROSTER_UPDATE_OK); /* 1 has no face yet */
    CHECK_INT(SET("1|An|5A1\n2|Chi|5A1\n"), ROSTER_UPDATE_CONFLICT);
    CHECK_INT(line, 2);
    CHECK_INT(SET("1|An|5A1\n"), ROSTER_UPDATE_CONFLICT);
    CHECK_INT(SET("1|An\n"), ROSTER_UPDATE_INVALID);
    CHECK_INT(parse_error, ROSTER_ERR_FORMAT);
    CHECK_INT(classroom_counts(&room).students, 2);
    CHECK_INT(classroom_forget(&room, 2), ESP_OK);
    CHECK_INT(SET("1|An|5A1\n"), ROSTER_UPDATE_OK);
#undef SET
    free(room.faces.embeddings);

    CHECK(!setup_is_complete(kv));
    CHECK_INT(setup_set_complete(kv, true), ESP_OK);
    CHECK(setup_is_complete(kv));
}

void test_faces(void)
{
    test_store();
    test_import();
}
