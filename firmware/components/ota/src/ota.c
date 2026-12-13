#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"

#include "net/uploader.h"
#include "net/wifi_link.h"
#include "ota/manifest.h"
#include "ota/ota.h"
#include "platform/clock.h"

#define FIRST_CHECK_S    60
#define CHECK_INTERVAL_S (6 * 60 * 60)
#define RETRY_INTERVAL_S (15 * 60)
#define HASH_CHUNK       4096

static const char *TAG = "ota";
static atomic_bool s_in_progress;

static bool boot_is_unconfirmed(void)
{
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

void ota_confirm_boot(void)
{
    if (!boot_is_unconfirmed()) return;
    const esp_err_t error = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "New image %s", error == ESP_OK ? "confirmed" : "could not be confirmed");
}

void ota_reject_boot(const char *reason)
{
    if (!boot_is_unconfirmed()) return;
    ESP_LOGE(TAG, "New image failed its health check (%s); rolling back", reason);
    esp_ota_mark_app_invalid_rollback_and_reboot();
}

static esp_err_t sha256_of_partition(const esp_partition_t *partition, size_t size, uint8_t out[32])
{
    uint8_t *chunk = heap_caps_malloc(HASH_CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (chunk == NULL) return ESP_ERR_NO_MEM;
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    bool ok = psa_crypto_init() == PSA_SUCCESS &&
              psa_hash_setup(&hash, PSA_ALG_SHA_256) == PSA_SUCCESS;
    for (size_t offset = 0; ok && offset < size; offset += HASH_CHUNK) {
        const size_t length = size - offset < HASH_CHUNK ? size - offset : HASH_CHUNK;
        ok = esp_partition_read(partition, offset, chunk, length) == ESP_OK &&
             psa_hash_update(&hash, chunk, length) == PSA_SUCCESS;
    }
    size_t written = 0;
    ok = ok && psa_hash_finish(&hash, out, 32, &written) == PSA_SUCCESS && written == 32;
    if (!ok) psa_hash_abort(&hash);
    free(chunk);
    return ok ? ESP_OK : ESP_FAIL;
}

static esp_err_t download(const ota_manifest_t *manifest, const esp_partition_t *target,
                          esp_https_ota_handle_t handle)
{
    esp_app_desc_t image;
    esp_err_t error = esp_https_ota_get_img_desc(handle, &image);
    if (error != ESP_OK) return error;
    if (strncmp(image.version, manifest->version, sizeof(image.version)) != 0) {
        ESP_LOGE(TAG, "Image is version %.32s, manifest says %s", image.version,
                 manifest->version);
        return ESP_ERR_INVALID_VERSION;
    }
    int reported = -10;
    while ((error = esp_https_ota_perform(handle)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        const int percent = (int)((uint64_t)esp_https_ota_get_image_len_read(handle) * 100 /
                                  manifest->size);
        if (percent >= reported + 10) {
            reported = percent;
            ESP_LOGI(TAG, "Downloading %d%%", percent);
        }
        vTaskDelay(1);
    }
    if (error != ESP_OK) return error;
    if (!esp_https_ota_is_complete_data_received(handle) ||
        esp_https_ota_get_image_len_read(handle) != (int)manifest->size) {
        return ESP_ERR_INVALID_SIZE;
    }
    uint8_t digest[32];
    error = sha256_of_partition(target, manifest->size, digest);
    if (error == ESP_OK && memcmp(digest, manifest->sha256, sizeof(digest)) != 0) {
        error = ESP_ERR_INVALID_CRC;
    }
    return error;
}

static esp_err_t install(const ota_manifest_t *manifest)
{
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (target == NULL || target->size < manifest->size) return ESP_ERR_INVALID_SIZE;
    ESP_LOGI(TAG, "Installing %s (%lu bytes) into %s", manifest->version,
             (unsigned long)manifest->size, target->label);
    const esp_http_client_config_t http = {
        .url = manifest->url,
        .timeout_ms = 30000,
        .keep_alive_enable = true,
        .max_redirection_count = 5,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
    };
    const esp_https_ota_config_t config = {.http_config = &http};
    esp_https_ota_handle_t handle = NULL;
    esp_err_t error = esp_https_ota_begin(&config, &handle);
    if (error != ESP_OK) return error;
    error = download(manifest, target, handle);
    if (error != ESP_OK) {
        esp_https_ota_abort(handle);
        return error;
    }
    error = esp_https_ota_finish(handle);
    if (error != ESP_OK) return error;
    ESP_LOGI(TAG, "%s verified; restarting into it", manifest->version);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

static int check_once(void)
{
    static char response[1024];
    static ota_manifest_t manifest;
    if (!clock_wall_valid() || !wifi_link_online()) return RETRY_INTERVAL_S;
    const char *version = esp_app_get_description()->version;
    if (uploader_fetch_ota_manifest(response, sizeof(response)) != ESP_OK ||
        !ota_manifest_parse(response, version, &manifest)) {
        ESP_LOGW(TAG, "No usable manifest; retrying later");
        return RETRY_INTERVAL_S;
    }
    if (!manifest.available) {
        ESP_LOGI(TAG, "%s is up to date", version);
        return CHECK_INTERVAL_S;
    }
    atomic_store(&s_in_progress, true);
    uploader_pause();
    const esp_err_t error = install(&manifest); /* restarts on success */
    uploader_resume();
    atomic_store(&s_in_progress, false);
    ESP_LOGE(TAG, "%s rejected: %s", manifest.version, esp_err_to_name(error));
    return RETRY_INTERVAL_S;
}

static void ota_task(void *argument)
{
    (void)argument;
    int wait_s = FIRST_CHECK_S;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000) * (TickType_t)wait_s);
        wait_s = check_once();
    }
}

esp_err_t ota_start(void)
{
    if (esp_ota_get_app_partition_count() < 2) return ESP_ERR_NOT_SUPPORTED;
    return xTaskCreatePinnedToCore(ota_task, "ota", 10240, NULL, 3, NULL, 1) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}

bool ota_in_progress(void)
{
    return atomic_load(&s_in_progress);
}
