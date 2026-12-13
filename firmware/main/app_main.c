/* Boot sequence of the attendance robot; duty.c takes over afterwards.
 *
 * Boot order matters: everything up to ota_confirm_boot() is the health
 * check of a freshly updated image, so a broken update rolls back on its
 * own. Audio, network and OTA come after it, because a missing speaker or
 * an offline router must never undo a good firmware. */

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_spiffs.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "attendance/attendance.h"
#include "audio/audio.h"
#include "duty.h"
#include "net/cloud_client.h"
#include "net/uploader.h"
#include "net/wifi_link.h"
#include "ota/ota.h"
#include "platform/clock.h"
#include "platform/device.h"
#include "portal/portal.h"
#include "setup/classroom.h"
#include "storage/config.h"
#include "storage/history.h"
#include "storage/settings.h"
#include "vision/camera.h"
#include "vision/face_engine.h"

#define DATA_DIR                "/spiffs"
#define DATA_PARTITION          "faces"
#define HISTORY_MAX_BYTES       (256 * 1024)

/* The setup network. The password is printed on the robot's QR sticker; a
 * git-ignored main/setup_ap_password.h sets it per batch. */
#define SETUP_AP_SSID           "RobotSetup"
#if __has_include("setup_ap_password.h")
#include "setup_ap_password.h"
#else
#define DEVICE_SETUP_AP_PASSWORD "RobotSetup-2026"
#endif

static const char *TAG = "app";
static history_t s_history;
EXT_RAM_BSS_ATTR static attendance_t s_attendance;
static classroom_t s_room;

/* Stops here with a fast blink; an unconfirmed update rolls back instead. */
static void halt(const char *reason)
{
    ota_reject_boot(reason);
    ESP_LOGE(TAG, "STOPPED: %s", reason);
    while (true) {
        led_blink(5, 150);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static bool partition_is_blank(const esp_partition_t *partition)
{
    uint8_t chunk[256];
    for (size_t offset = 0; offset < partition->size; offset += sizeof(chunk)) {
        if (esp_partition_read(partition, offset, chunk, sizeof(chunk)) != ESP_OK) return false;
        for (size_t i = 0; i < sizeof(chunk); i++) {
            if (chunk[i] != 0xff) return false;
        }
    }
    return true;
}

/* The data partition holds faces and unsent events: format it only when it
 * is factory-blank, never because mounting failed. */
static esp_err_t mount_data(void)
{
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, DATA_PARTITION);
    if (partition == NULL) return ESP_ERR_NOT_FOUND;
    const esp_vfs_spiffs_conf_t config = {
        .base_path = DATA_DIR,
        .partition_label = DATA_PARTITION,
        .max_files = 10,
        .format_if_mount_failed = partition_is_blank(partition),
    };
    const esp_err_t error = esp_vfs_spiffs_register(&config);
    if (error != ESP_OK) return error;
    size_t total = 0, used = 0;
    if (esp_spiffs_info(DATA_PARTITION, &total, &used) == ESP_OK) {
        ESP_LOGI(TAG, "Data partition: %u of %u bytes used", (unsigned)used, (unsigned)total);
    }
    return ESP_OK;
}

/* Brings up Wi-Fi, and with settings also upload and updates. Returns true
 * when events are being uploaded. */
static bool start_network(const config_values_t *config, const char *version)
{
    if (wifi_link_init() != ESP_OK || cloud_client_init() != ESP_OK) {
        ESP_LOGE(TAG, "Network unavailable");
        return false;
    }
    if (config == NULL) {
        ESP_LOGW(TAG, "No Wi-Fi settings yet");
        return false;
    }
    wifi_link_join(config->wifi_ssid, config->wifi_password);
    const uploader_config_t uploader = {
        .cloud_url = config->cloud_url,
        .device_secret = config->device_secret,
        .device_id = config->device_id,
        .firmware_version = version,
        .data_dir = DATA_DIR,
    };
    if (uploader_start(&uploader) != ESP_OK) return false;
    if (ota_start() != ESP_OK) ESP_LOGW(TAG, "OTA unavailable");
    return true;
}

void app_main(void)
{
    clock_init_timezone();
    led_init();
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "=== Attendance robot %s (reset reason %d) ===", app->version,
             (int)esp_reset_reason());
    led_blink(3, 100);

    /* ---- health-checked core ---- */
    /* Never auto-erase NVS: it holds the settings. */
    if (nvs_flash_init() != ESP_OK) halt("NVS unavailable");
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) == 0) halt("PSRAM unavailable");
    if (mount_data() != ESP_OK) halt("data partition unavailable");
    if (camera_start() != ESP_OK) halt("camera unavailable");
    if (face_engine_start() != ESP_OK) halt("face engine unavailable");
    const kv_t *kv = kv_nvs();
    /* v3 opened its face database with the mount point itself as the path. */
    if (classroom_open(&s_room, DATA_DIR, DATA_DIR, kv) != ESP_OK) halt("face store unavailable");
    ota_confirm_boot();
    const classroom_counts_t counts = classroom_counts(&s_room);
    ESP_LOGI(TAG, "%d students, %d enrolled", counts.students, counts.enrolled);

    /* ---- best-effort peripherals and network ---- */
    audio_settings_t audio = audio_settings_load(kv);
    audio.volume = AUDIO_VOLUME_MAX; /* tested classroom level; older robots saved 18 */
    if (audio_start(&audio) != ESP_OK) ESP_LOGW(TAG, "Audio unavailable");
    if (history_open(&s_history, DATA_DIR, HISTORY_MAX_BYTES) != ESP_OK) {
        ESP_LOGE(TAG, "Local history unavailable");
    }
    static config_values_t config;
    const bool configured = config_load(kv, &config, NULL) == ESP_OK;
    const bool uploading = start_network(configured ? &config : NULL, app->version);

    const portal_config_t portal = {
        .ap_ssid = SETUP_AP_SSID,
        .ap_password = DEVICE_SETUP_AP_PASSWORD,
        .firmware_version = app->version,
        .room = &s_room,
        .kv = kv,
        .uploader_running = uploading,
    };
    portal_init(&portal);

    const attendance_config_t attendance = {
        .history = &s_history,
        .device_id = configured ? config.device_id : "unconfigured",
        .stage = uploading ? uploader_stage : NULL,
    };
    if (attendance_init(&s_attendance, &attendance) != ESP_OK) halt("attendance unavailable");
    const duty_config_t duty = {.attendance = &s_attendance, .room = &s_room, .kv = kv,
                                .configured = configured};
    duty_run(&duty);
}
