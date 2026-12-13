/* Boot sequence and recognition loop of the attendance robot.
 *
 * Boot order matters: everything up to ota_confirm_boot() is the health
 * check of a freshly updated image, so a broken update rolls back on its
 * own. Audio, network and OTA come after it, because a missing speaker or
 * an offline router must never undo a good firmware. */

#include <string.h>

#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_partition.h"
#include "esp_spiffs.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "attendance/attendance.h"
#include "audio/audio.h"
#include "net/cloud_client.h"
#include "net/uploader.h"
#include "net/wifi_link.h"
#include "ota/ota.h"
#include "platform/clock.h"
#include "platform/device.h"
#include "storage/config.h"
#include "storage/history.h"
#include "storage/identity.h"
#include "storage/settings.h"
#include "vision/camera.h"
#include "vision/face_engine.h"

#define DATA_DIR                "/spiffs"
#define DATA_PARTITION          "faces"
#define HISTORY_MAX_BYTES       (256 * 1024)
#define CLOCK_WAIT_S            30
#define CAMERA_FAILURE_LIMIT    3

static const char *TAG = "app";
static history_t s_history;
static attendance_t s_attendance;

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

static void check_identities(const kv_t *kv)
{
    const int faces = face_engine_count();
    const int students = identity_count(kv);
    ESP_LOGI(TAG, "%d faces, %d students, enrollment %s", faces, students,
             identity_enrollment_complete(kv) ? "complete" : "open");
    if (faces != students) {
        ESP_LOGE(TAG, "Face and student databases disagree; re-enroll in the setup portal");
    }
}

static void wait_for_clock(void)
{
    for (int second = 0; second < CLOCK_WAIT_S && !clock_wall_valid(); second++) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (!clock_wall_valid()) {
        ESP_LOGW(TAG, "No clock yet; attendance is held and dated when it arrives");
    }
}

static void on_match(const kv_t *kv, const face_result_t *face)
{
    identity_t student;
    if (identity_get(kv, (uint16_t)face->face_id, &student) != ESP_OK) {
        ESP_LOGE(TAG, "Face %d has no student record", face->face_id);
        led_blink(4, 200);
        return;
    }
    switch (attendance_record(&s_attendance, &student, face->similarity_milli)) {
        case ATTENDANCE_RECORDED:
        case ATTENDANCE_HELD:
            audio_greet(student.student_id);
            led_blink(2, 150);
            ESP_LOGI(TAG, "ATTENDANCE STT %u %s (face %d, %d‰)", (unsigned)student.student_id,
                     student.name, face->face_id, face->similarity_milli);
            break;
        case ATTENDANCE_DUPLICATE:
            audio_play(SOUND_DUPLICATE);
            led_blink(1, 100);
            break;
        case ATTENDANCE_HELD_FULL:
            audio_play(SOUND_NO_CLOCK);
            led_blink(3, 200);
            break;
        case ATTENDANCE_FAILED:
            audio_play(SOUND_ERROR);
            led_blink(4, 200);
            break;
    }
}

static void recognition_loop(const kv_t *kv)
{
    ESP_LOGI(TAG, "Recognition running");
    audio_play(SOUND_READY);
    int camera_failures = 0;
    while (true) {
        if (ota_in_progress()) {
            led_set(false);
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        led_set(true);
        const int dated = attendance_flush_held(&s_attendance);
        if (dated > 0) ESP_LOGI(TAG, "Dated and saved %d held events", dated);

        const face_result_t face = face_engine_recognize();
        camera_failures = face.state == FACE_CAMERA_ERROR ? camera_failures + 1 : 0;
        switch (face.state) {
            case FACE_MATCH:
                on_match(kv, &face);
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
            case FACE_NONE:
                vTaskDelay(pdMS_TO_TICKS(200));
                break;
            case FACE_CAMERA_ERROR:
                if (camera_failures >= CAMERA_FAILURE_LIMIT) {
                    camera_failures = 0;
                    if (camera_restart() != ESP_OK) audio_play(SOUND_ERROR);
                }
                vTaskDelay(pdMS_TO_TICKS(500));
                break;
            default:
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
        }
    }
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
    /* Never auto-erase NVS: it holds the settings and the student list. */
    if (nvs_flash_init() != ESP_OK) halt("NVS unavailable");
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) == 0) halt("PSRAM unavailable");
    if (mount_data() != ESP_OK) halt("data partition unavailable");
    if (camera_start() != ESP_OK) halt("camera unavailable");
    if (face_engine_start(DATA_DIR) != ESP_OK) halt("face engine unavailable");
    ota_confirm_boot();

    const kv_t *kv = kv_nvs();
    check_identities(kv);

    /* ---- best-effort peripherals and network ---- */
    audio_settings_t audio = audio_settings_load(kv);
    audio.volume = AUDIO_VOLUME_MAX; /* tested classroom level; older robots saved 18 */
    if (audio_start(&audio) != ESP_OK) ESP_LOGW(TAG, "Audio unavailable");

    static config_values_t config;
    config_status_t status;
    const bool configured = config_load(kv, &config, &status) == ESP_OK;
    if (!configured) ESP_LOGE(TAG, "No Wi-Fi/cloud settings; configure in the setup portal");

    if (history_open(&s_history, DATA_DIR, HISTORY_MAX_BYTES) != ESP_OK) {
        ESP_LOGE(TAG, "Local history unavailable");
    }
    bool uploading = false;
    if (configured) {
        ESP_ERROR_CHECK(esp_netif_init());
        ESP_ERROR_CHECK(esp_event_loop_create_default());
        ESP_ERROR_CHECK(cloud_client_init());
        wifi_link_start(config.wifi_ssid, config.wifi_password);
        wait_for_clock();
        const uploader_config_t cloud = {
            .cloud_url = config.cloud_url,
            .device_secret = config.device_secret,
            .device_id = config.device_id,
            .firmware_version = app->version,
            .data_dir = DATA_DIR,
        };
        uploading = uploader_start(&cloud) == ESP_OK;
        if (uploading && ota_start() != ESP_OK) ESP_LOGW(TAG, "OTA unavailable");
    }

    const attendance_config_t attendance = {
        .history = &s_history,
        .device_id = configured ? config.device_id : "unconfigured",
        .stage = uploading ? uploader_stage : NULL,
    };
    if (attendance_init(&s_attendance, &attendance) != ESP_OK) halt("attendance unavailable");
    recognition_loop(kv);
}
