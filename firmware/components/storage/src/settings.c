#include <stddef.h>
#include <string.h>

#include "platform/crc32.h"
#include "storage/settings.h"

_Static_assert(sizeof(audio_settings_record_t) == 12, "audio settings layout changed");

#define AUDIO_NAMESPACE "audio_cfg"
#define AUDIO_KEY       "settings"
#define SETUP_NAMESPACE "maintenance"
#define SETUP_KEY       "enroll_once"
#define DONE_NAMESPACE  "student_db"
#define DONE_KEY        "enroll_done"

static uint32_t audio_checksum(const audio_settings_record_t *record)
{
    return crc32_compute(record, offsetof(audio_settings_record_t, checksum));
}

void audio_settings_encode(const audio_settings_t *settings, audio_settings_record_t *record)
{
    memset(record, 0, sizeof(*record));
    record->magic = AUDIO_SETTINGS_MAGIC;
    record->schema_version = AUDIO_SETTINGS_VERSION;
    record->enabled = settings->enabled ? 1U : 0U;
    record->volume = settings->volume > AUDIO_VOLUME_MAX ? AUDIO_VOLUME_MAX : settings->volume;
    record->checksum = audio_checksum(record);
}

bool audio_settings_decode(const audio_settings_record_t *record, audio_settings_t *settings)
{
    if (record == NULL || settings == NULL || record->magic != AUDIO_SETTINGS_MAGIC ||
        record->schema_version != AUDIO_SETTINGS_VERSION || record->enabled > 1 ||
        record->volume > AUDIO_VOLUME_MAX || record->checksum != audio_checksum(record)) {
        return false;
    }
    settings->enabled = record->enabled == 1;
    settings->volume = record->volume;
    return true;
}

audio_settings_t audio_settings_load(const kv_t *kv)
{
    audio_settings_t settings = {.enabled = true, .volume = AUDIO_VOLUME_MAX};
    if (kv == NULL) return settings;
    audio_settings_record_t record;
    size_t size = sizeof(record);
    audio_settings_t stored;
    if (kv->get_blob(kv->context, AUDIO_NAMESPACE, AUDIO_KEY, &record, &size) == ESP_OK &&
        size == sizeof(record) && audio_settings_decode(&record, &stored)) {
        settings = stored;
    }
    return settings;
}

esp_err_t audio_settings_save(const kv_t *kv, const audio_settings_t *settings)
{
    if (kv == NULL || settings == NULL) return ESP_ERR_INVALID_ARG;
    audio_settings_record_t record;
    audio_settings_encode(settings, &record);
    return kv->set_blob(kv->context, AUDIO_NAMESPACE, AUDIO_KEY, &record, sizeof(record));
}

bool setup_request_pending(const kv_t *kv)
{
    uint8_t value = 0;
    return kv != NULL &&
           kv->get_u8(kv->context, SETUP_NAMESPACE, SETUP_KEY, &value) == ESP_OK && value == 1;
}

esp_err_t setup_request_set(const kv_t *kv)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->set_u8(kv->context, SETUP_NAMESPACE, SETUP_KEY, 1);
}

esp_err_t setup_request_clear(const kv_t *kv)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->erase_key(kv->context, SETUP_NAMESPACE, SETUP_KEY);
}

bool setup_is_complete(const kv_t *kv)
{
    uint8_t value = 0;
    return kv != NULL &&
           kv->get_u8(kv->context, DONE_NAMESPACE, DONE_KEY, &value) == ESP_OK && value == 1;
}

esp_err_t setup_set_complete(const kv_t *kv, bool complete)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->set_u8(kv->context, DONE_NAMESPACE, DONE_KEY, complete ? 1 : 0);
}
