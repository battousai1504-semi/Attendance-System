#include <stdatomic.h>
#include <stdlib.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "connect_job.h"
#include "net/uploader.h"
#include "net/wifi_link.h"
#include "platform/clock.h"

#define JOIN_TIMEOUT_S  25
#define CLOCK_TIMEOUT_S 15

typedef struct {
    const kv_t *kv;
    config_values_t config;
    bool cloud_changed;
    const char *firmware_version;
} job_t;

static const char *TAG = "connect";
static atomic_int s_state;
static atomic_bool s_cloud_saved;

static connect_state_t run(const job_t *job)
{
    vTaskDelay(pdMS_TO_TICKS(800)); /* let the HTTP answer reach the phone first */
    switch (wifi_link_try(job->config.wifi_ssid, job->config.wifi_password, JOIN_TIMEOUT_S)) {
        case WIFI_JOIN_OK: break;
        case WIFI_JOIN_WRONG_PASSWORD: return CONNECT_WRONG_PASSWORD;
        case WIFI_JOIN_NOT_FOUND: return CONNECT_NOT_FOUND;
        default: return CONNECT_JOIN_FAILED;
    }
    atomic_store(&s_state, CONNECT_CHECKING);
    for (int i = 0; i < CLOCK_TIMEOUT_S && !clock_wall_valid(); i++) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    const bool internet = clock_wall_valid();
    const bool accepted = internet && uploader_probe(&job->config, job->firmware_version);
    if (job->cloud_changed && !accepted) {
        return internet ? CONNECT_CLOUD_REJECTED : CONNECT_NO_INTERNET;
    }
    if (config_save(job->kv, &job->config, NULL) != ESP_OK) return CONNECT_NOT_SAVED;
    if (job->cloud_changed) atomic_store(&s_cloud_saved, true);
    return accepted ? CONNECT_SAVED : CONNECT_SAVED_NO_INTERNET;
}

static void job_task(void *argument)
{
    job_t *job = argument;
    const connect_state_t result = run(job);
    free(job);
    ESP_LOGI(TAG, "Result: %s", connect_job_code(result));
    atomic_store(&s_state, result);
    vTaskDelete(NULL);
}

bool connect_job_start(const kv_t *kv, const config_values_t *config, bool cloud_changed,
                       const char *firmware_version)
{
    const connect_state_t state = connect_job_state();
    if (state == CONNECT_JOINING || state == CONNECT_CHECKING) return false;
    job_t *job = malloc(sizeof(*job));
    if (job == NULL) return false;
    *job = (job_t){kv, *config, cloud_changed, firmware_version};
    atomic_store(&s_state, CONNECT_JOINING);
    if (xTaskCreatePinnedToCore(job_task, "connect", 8192, job, 4, NULL, 1) != pdPASS) {
        free(job);
        atomic_store(&s_state, CONNECT_JOIN_FAILED);
        return false;
    }
    return true;
}

connect_state_t connect_job_state(void)
{
    return (connect_state_t)atomic_load(&s_state);
}

bool connect_job_cloud_saved(void)
{
    return atomic_load(&s_cloud_saved);
}

const char *connect_job_code(connect_state_t state)
{
    switch (state) {
        case CONNECT_IDLE: return "idle";
        case CONNECT_JOINING: return "joining";
        case CONNECT_CHECKING: return "checking";
        case CONNECT_SAVED: return "saved";
        case CONNECT_SAVED_NO_INTERNET: return "saved_no_internet";
        case CONNECT_WRONG_PASSWORD: return "wrong_password";
        case CONNECT_NOT_FOUND: return "not_found";
        case CONNECT_JOIN_FAILED: return "join_failed";
        case CONNECT_NO_INTERNET: return "no_internet";
        case CONNECT_CLOUD_REJECTED: return "cloud_rejected";
        case CONNECT_NOT_SAVED: return "not_saved";
    }
    return "unknown";
}
