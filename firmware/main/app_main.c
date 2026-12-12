/* Foundation build (rewrite phase 1): mounts storage and reports what a
 * deployed robot holds. Recognition, audio, networking and the setup
 * portal arrive in phase 2-3; until then flash the v3 image for real use. */

#include <stdlib.h>

#include "esp_log.h"
#include "esp_spiffs.h"
#include "nvs_flash.h"

#include "platform/clock.h"
#include "storage/config.h"
#include "storage/identity.h"
#include "storage/roster.h"

static const char *TAG = "app";

#define DATA_DIR "/spiffs"

void app_main(void)
{
    clock_init_timezone();
    ESP_LOGI(TAG, "Robot attendance foundation build");

    /* Never erase NVS automatically: it holds identities and settings. */
    const esp_err_t nvs_error = nvs_flash_init();
    if (nvs_error != ESP_OK) {
        ESP_LOGE(TAG, "NVS unavailable (%s); not erasing it", esp_err_to_name(nvs_error));
        return;
    }
    const esp_vfs_spiffs_conf_t spiffs = {
        .base_path = DATA_DIR,
        .partition_label = "faces",
        .max_files = 8,
        .format_if_mount_failed = false,
    };
    const esp_err_t spiffs_error = esp_vfs_spiffs_register(&spiffs);
    if (spiffs_error != ESP_OK) {
        ESP_LOGE(TAG, "Data partition unavailable: %s", esp_err_to_name(spiffs_error));
    }

    const kv_t *kv = kv_nvs();
    config_values_t config;
    config_status_t status;
    const esp_err_t config_error = config_load(kv, &config, &status);
    ESP_LOGI(TAG, "Config: %s generation=%lu device=%s",
             config_error == ESP_OK ? "valid" : "missing",
             (unsigned long)status.generation,
             config_error == ESP_OK ? config.device_id : "-");

    roster_t *roster = calloc(1, sizeof(*roster));
    const bool has_roster = roster != NULL && roster_load(DATA_DIR, roster) == ESP_OK;
    ESP_LOGI(TAG, "Identities: %d enrolled, enrollment %s; roster: %u students",
             identity_count(kv), identity_enrollment_complete(kv) ? "complete" : "open",
             has_roster ? (unsigned)roster->count : 0U);
    free(roster);
}
