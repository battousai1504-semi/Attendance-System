#pragma once

/* Small persistent settings: audio on/off and volume, and the latched
 * "open the setup portal after restart" request. Layouts match v3 (NVS
 * "audio_cfg"/"settings" record, "maintenance"/"enroll_once" u8,
 * "student_db"/"enroll_done" u8). */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/kv.h"

#define AUDIO_SETTINGS_MAGIC   0x41554433U
#define AUDIO_SETTINGS_VERSION 1U
#define AUDIO_VOLUME_MAX       30

typedef struct {
    bool enabled;
    uint8_t volume; /* 0..AUDIO_VOLUME_MAX */
} audio_settings_t;

typedef struct {
    uint32_t magic;
    uint16_t schema_version;
    uint8_t enabled;
    uint8_t volume;
    uint32_t checksum; /* CRC-32 of the bytes before it */
} audio_settings_record_t;

/* ---- pure codec ---- */
void audio_settings_encode(const audio_settings_t *settings, audio_settings_record_t *record);
bool audio_settings_decode(const audio_settings_record_t *record, audio_settings_t *settings);

/* ---- store ---- */
/* Default (enabled, maximum volume) when nothing valid is stored. */
audio_settings_t audio_settings_load(const kv_t *kv);
esp_err_t audio_settings_save(const kv_t *kv, const audio_settings_t *settings);

bool setup_request_pending(const kv_t *kv);
esp_err_t setup_request_set(const kv_t *kv);
esp_err_t setup_request_clear(const kv_t *kv);

/* The teacher finished setup ("Xong"). Until then the robot returns to the
 * setup page after a power cut. */
bool setup_is_complete(const kv_t *kv);
esp_err_t setup_set_complete(const kv_t *kv, bool complete);
