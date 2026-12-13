#include "harness.h"
#include "storage/settings.h"

void test_settings(void)
{
    audio_settings_record_t record;
    CHECK_INT(test_read_fixture("audio_settings_enabled_30.bin", &record, sizeof(record)),
              sizeof(record));
    audio_settings_t settings;
    CHECK(audio_settings_decode(&record, &settings));
    CHECK(settings.enabled);
    CHECK_INT(settings.volume, 30);
    record.volume = 31;
    CHECK(!audio_settings_decode(&record, &settings));

    kv_fake_reset();
    const kv_t *kv = kv_fake();
    settings = audio_settings_load(kv);
    CHECK(settings.enabled);
    CHECK_INT(settings.volume, AUDIO_VOLUME_MAX);
    settings = (audio_settings_t){.enabled = false, .volume = 12};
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
