#include "harness.h"
#include "storage/identity.h"
#include "storage/settings.h"

static identity_t make(uint16_t face, uint16_t student, const char *name)
{
    identity_t identity = {.face_id = face, .student_id = student};
    snprintf(identity.name, sizeof(identity.name), "%s", name);
    snprintf(identity.class_name, sizeof(identity.class_name), "5A1");
    return identity;
}

void test_identity(void)
{
    identity_t identity;
    char value[IDENTITY_VALUE_SIZE];

    /* Codec, including every v3 variant still on deployed robots. */
    identity = make(2, 7, "Lý Văn Tèo");
    CHECK(identity_encode(&identity, value, sizeof(value)));
    CHECK_STR(value, "Lý Văn Tèo|5A1|7");
    CHECK(identity_decode(2, value, &identity));
    CHECK_INT(identity.student_id, 7);
    CHECK_INT(identity.face_id, 2);

    CHECK(identity_decode(4, "Vũ Đình Mẫu|5A1", &identity));
    CHECK_INT(identity.student_id, 4); /* legacy: STT = face index */
    CHECK_STR(identity.class_name, "5A1");
    CHECK(identity_decode(5, "Nguyen%20Van+A|", &identity));
    CHECK_STR(identity.name, "Nguyen Van+A"); /* early v3: raw form value */
    CHECK(identity_decode(6, "Only Name", &identity));
    CHECK_STR(identity.class_name, "");

    CHECK(!identity_decode(1, "A|5A1|0", &identity));
    CHECK(!identity_decode(1, "A|5A1|51", &identity));
    CHECK(!identity_decode(1, "A|5A1|x", &identity));
    CHECK(!identity_decode(1, "|5A1|3", &identity));
    CHECK(!identity_decode(0, "A|5A1|3", &identity));
    identity = make(1, 1, "Bad|Name");
    CHECK(!identity_encode(&identity, value, sizeof(value)));

    /* Store. */
    kv_fake_reset();
    const kv_t *kv = kv_fake();
    CHECK_INT(identity_count(kv), 0);
    identity = make(1, 3, "Học sinh C");
    CHECK_INT(identity_put(kv, &identity), ESP_OK);
    identity = make(2, 1, "Học sinh A");
    CHECK_INT(identity_put(kv, &identity), ESP_OK);
    CHECK_INT(kv->set_str(kv->context, "student_db", "s003", "Legacy Kid|5A1"), ESP_OK);
    CHECK_INT(identity_count(kv), 3);

    uint16_t face = 0;
    CHECK_INT(identity_find_student(kv, 1, &face), ESP_OK);
    CHECK_INT(face, 2);
    CHECK_INT(identity_find_student(kv, 3, &face), ESP_OK); /* not the legacy face 3 */
    CHECK_INT(face, 1);
    CHECK_INT(identity_find_student(kv, 9, &face), ESP_ERR_NOT_FOUND);
    CHECK_INT(identity_get(kv, 3, &identity), ESP_OK);
    CHECK_INT(identity.student_id, 3);

    CHECK_INT(identity_remove(kv, 2), ESP_OK);
    CHECK_INT(identity_get(kv, 2, &identity), ESP_ERR_NOT_FOUND);
    CHECK_INT(identity_remove(kv, 2), ESP_OK);

    CHECK(!identity_enrollment_complete(kv));
    CHECK_INT(identity_set_enrollment_complete(kv, true), ESP_OK);
    CHECK(identity_enrollment_complete(kv));
    CHECK_INT(identity_clear_all(kv), ESP_OK);
    CHECK_INT(identity_count(kv), 0);
    CHECK(!identity_enrollment_complete(kv)); /* cleared with the identities, as in v3 */

    /* Audio settings and the setup-portal request. */
    audio_settings_record_t record;
    CHECK_INT(test_read_fixture("audio_settings_enabled_30.bin", &record, sizeof(record)),
              sizeof(record));
    audio_settings_t settings;
    CHECK(audio_settings_decode(&record, &settings));
    CHECK(settings.enabled);
    CHECK_INT(settings.volume, 30);
    record.volume = 31;
    CHECK(!audio_settings_decode(&record, &settings));

    settings = audio_settings_load(kv);
    CHECK(settings.enabled);
    CHECK_INT(settings.volume, AUDIO_VOLUME_MAX);
    settings.enabled = false;
    settings.volume = 12;
    CHECK_INT(audio_settings_save(kv, &settings), ESP_OK);
    settings = audio_settings_load(kv);
    CHECK(!settings.enabled);
    CHECK_INT(settings.volume, 12);

    CHECK(!setup_request_pending(kv));
    CHECK_INT(setup_request_set(kv), ESP_OK);
    CHECK(setup_request_pending(kv));
    CHECK_INT(setup_request_clear(kv), ESP_OK);
    CHECK(!setup_request_pending(kv));
    CHECK_INT(setup_request_clear(kv), ESP_OK);
}
