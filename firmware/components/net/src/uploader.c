#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "net/cloud_client.h"
#include "net/protocol.h"
#include "net/uploader.h"
#include "net/wifi_link.h"
#include "platform/clock.h"
#include "platform/device.h"
#include "storage/config.h"

#define TASK_STACK       8192
#define TASK_PRIORITY    4
#define TASK_CORE        1
#define OUTBOX_CAPACITY  500
#define HEARTBEAT_S      60
#define IDLE_POLL_MS     5000
#define TRY_GROUPS_AGAIN_S 3600

static const char *TAG = "uploader";

static struct {
    config_values_t cloud; /* url, device id and secret */
    char firmware_version[32];
    cloud_identity_t identity;
    outbox_t outbox;
    SemaphoreHandle_t outbox_mutex;
    TaskHandle_t task;
    atomic_bool paused;
    outbox_event_t *events; /* the group being sent, in PSRAM */
    char *request;
    bool one_by_one;        /* the server is older and takes no groups */
    int64_t try_groups_at;  /* it may have been updated by then */
    /* Telemetry reported by the next heartbeat. */
    uint32_t failures;
    uint32_t reported_failures;
    uint32_t latency_ms;
    char last_error[96];
} s;

static void lock(void) { xSemaphoreTake(s.outbox_mutex, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s.outbox_mutex); }

static void wake(void)
{
    if (s.task != NULL) xTaskNotifyGive(s.task);
}

int uploader_pending(void)
{
    if (s.outbox_mutex == NULL) return 0;
    lock();
    const int count = outbox_count(&s.outbox);
    unlock();
    return count;
}

esp_err_t uploader_stage(void *context, const outbox_event_t *event)
{
    (void)context;
    if (s.outbox_mutex == NULL) return ESP_ERR_INVALID_STATE;
    lock();
    const esp_err_t error = outbox_append(&s.outbox, event);
    unlock();
    if (error == ESP_OK) wake();
    return error;
}

static void note_failure(const char *what, esp_err_t error, int http_status)
{
    s.failures++;
    if (s.failures > s.reported_failures) s.reported_failures = s.failures;
    snprintf(s.last_error, sizeof(s.last_error), "%s:%s:http_%d", what,
             esp_err_to_name(error), http_status);
}

/* Sends the first count events of s.events; returns how many the cloud took
 * over, 0 on failure. */
static int send_events(int count, int waiting)
{
    const char *acknowledged = s.one_by_one ? "event_id" : "last_event_id";
    if (s.one_by_one) {
        count = cloud_build_attendance(&s.identity, s.events, s.request, CLOUD_BATCH_MAX) ? 1 : 0;
    } else {
        count = cloud_build_batch(&s.identity, s.events, count, waiting, s.request, CLOUD_BATCH_MAX);
    }
    if (count == 0) {
        note_failure("attendance_json", ESP_ERR_INVALID_SIZE, 0);
        return 0;
    }
    const outbox_event_t *last = &s.events[count - 1];
    static cloud_response_t response;
    const esp_err_t error = cloud_post(s.cloud.cloud_url, s.request, &response);
    const bool answered = error == ESP_OK && response.complete && response.json;
    if (answered && cloud_response_accepts(response.body, acknowledged, last->event_id)) {
        s.failures = 0;
        s.latency_ms = response.latency_ms;
        ESP_LOGI(TAG, "Uploaded %d, last %s STT %u, in %lu ms", count, last->event_id,
                 (unsigned)last->student_id, (unsigned long)response.latency_ms);
        return count;
    }
    if (answered && !s.one_by_one && strstr(response.body, "unknown_request_type") != NULL) {
        ESP_LOGW(TAG, "Older server: sending one at a time");
        s.one_by_one = true;
        s.try_groups_at = clock_monotonic_s() + TRY_GROUPS_AGAIN_S;
        return send_events(1, waiting);
    }
    note_failure("attendance", error, response.http_status);
    ESP_LOGW(TAG, "Upload of %d from %s failed (%s): %s http=%d body='%.120s'", count,
             s.events[0].event_id,
             cloud_classify_failure(error != ESP_OK, response.http_status, response.body) ==
                     CLOUD_RETRY ? "will retry" : "rejected",
             esp_err_to_name(error), response.http_status, response.body);
    return 0;
}

static bool send_heartbeat(void)
{
    const cloud_heartbeat_t heartbeat = {
        .uptime_s = (uint32_t)clock_monotonic_s(),
        .rssi = wifi_link_rssi(),
        .free_heap = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        .free_psram = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        .pending_events = (uint32_t)uploader_pending(),
        .sync_latency_ms = s.latency_ms,
        .consecutive_failures = s.reported_failures,
        .last_error = s.last_error,
    };
    char request[CLOUD_REQUEST_MAX];
    if (!cloud_build_heartbeat(&s.identity, &heartbeat, request, sizeof(request))) {
        note_failure("heartbeat_json", ESP_ERR_INVALID_SIZE, 0);
        return false;
    }
    static cloud_response_t response;
    const esp_err_t error = cloud_post(s.cloud.cloud_url, request, &response);
    if (error == ESP_OK && response.complete && response.json &&
        cloud_response_accepts(response.body, "device_id", s.identity.device_id)) {
        s.failures = 0;
        s.reported_failures = 0;
        s.last_error[0] = '\0';
        s.latency_ms = response.latency_ms;
        ESP_LOGI(TAG, "Heartbeat ok: rssi=%d heap=%lu (lowest %lu) psram=%lu pending=%lu %lu ms",
                 heartbeat.rssi, (unsigned long)heartbeat.free_heap,
                 (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned long)heartbeat.free_psram, (unsigned long)heartbeat.pending_events,
                 (unsigned long)response.latency_ms);
        return true;
    }
    note_failure("heartbeat", error, response.http_status);
    ESP_LOGW(TAG, "Heartbeat failed: %s http=%d", esp_err_to_name(error), response.http_status);
    return false;
}

/* Uploads the oldest events and removes them once acknowledged. */
static bool drain_group(void)
{
    if (s.one_by_one && clock_monotonic_s() >= s.try_groups_at) s.one_by_one = false;
    lock();
    const int count = outbox_peek(&s.outbox, s.events, CLOUD_BATCH_EVENTS);
    const int waiting = outbox_count(&s.outbox);
    unlock();
    const int sent = count > 0 ? send_events(count, waiting) : 0;
    if (sent == 0) return false;
    lock();
    const esp_err_t popped = outbox_pop(&s.outbox, sent, s.events[sent - 1].event_id);
    unlock();
    if (popped != ESP_OK) {
        note_failure("outbox_ack", popped, 0);
        return false;
    }
    return true;
}

static void uploader_task(void *argument)
{
    (void)argument;
    int64_t next_heartbeat = 0;
    while (true) {
        if (atomic_load(&s.paused) || !clock_wall_valid() || !wifi_link_online()) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
            continue;
        }
        bool failed = false;
        while (!failed && !atomic_load(&s.paused) && uploader_pending() > 0) {
            failed = !drain_group();
        }
        if (!failed && clock_monotonic_s() >= next_heartbeat) {
            failed = !send_heartbeat();
            if (!failed) next_heartbeat = clock_monotonic_s() + HEARTBEAT_S;
        }
        if (failed) {
            const uint32_t delay = cloud_backoff_ms(s.failures, device_random32());
            ESP_LOGW(TAG, "Backing off %lu ms after %lu failures", (unsigned long)delay,
                     (unsigned long)s.failures);
            vTaskDelay(pdMS_TO_TICKS(delay));
            continue;
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(IDLE_POLL_MS));
    }
}

esp_err_t uploader_start(const uploader_config_t *config)
{
    if (s.task != NULL) return ESP_ERR_INVALID_STATE;
    if (config == NULL || config->data_dir == NULL) return ESP_ERR_INVALID_ARG;
    memset(&s, 0, sizeof(s));
    snprintf(s.cloud.cloud_url, sizeof(s.cloud.cloud_url), "%s", config->cloud_url);
    snprintf(s.cloud.device_id, sizeof(s.cloud.device_id), "%s", config->device_id);
    snprintf(s.cloud.device_secret, sizeof(s.cloud.device_secret), "%s", config->device_secret);
    snprintf(s.firmware_version, sizeof(s.firmware_version), "%s", config->firmware_version);
    s.identity = (cloud_identity_t){.device_id = s.cloud.device_id,
                                    .device_secret = s.cloud.device_secret,
                                    .firmware_version = s.firmware_version};
    s.outbox_mutex = xSemaphoreCreateMutex();
    s.events = heap_caps_malloc(CLOUD_BATCH_EVENTS * sizeof(*s.events), MALLOC_CAP_SPIRAM);
    s.request = heap_caps_malloc(CLOUD_BATCH_MAX, MALLOC_CAP_SPIRAM);
    if (s.outbox_mutex == NULL || s.events == NULL || s.request == NULL) return ESP_ERR_NO_MEM;
    const esp_err_t opened = outbox_open(&s.outbox, config->data_dir, OUTBOX_CAPACITY);
    if (opened != ESP_OK) return opened;
    ESP_LOGI(TAG, "Ready: %d events waiting", outbox_count(&s.outbox));
    if (xTaskCreatePinnedToCore(uploader_task, "uploader", TASK_STACK, NULL, TASK_PRIORITY,
                                &s.task, TASK_CORE) != pdPASS) {
        s.task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool uploader_probe(const config_values_t *config, const char *firmware_version)
{
    const cloud_identity_t identity = {.device_id = config->device_id,
                                       .device_secret = config->device_secret,
                                       .firmware_version = firmware_version};
    const cloud_heartbeat_t heartbeat = {.uptime_s = (uint32_t)clock_monotonic_s(),
                                         .rssi = wifi_link_rssi()};
    char request[CLOUD_REQUEST_MAX];
    cloud_response_t *response = malloc(sizeof(*response));
    const bool accepted =
        response != NULL &&
        cloud_build_heartbeat(&identity, &heartbeat, request, sizeof(request)) &&
        cloud_post(config->cloud_url, request, response) == ESP_OK && response->complete &&
        response->json && cloud_response_accepts(response->body, "device_id", config->device_id);
    free(response);
    return accepted;
}

esp_err_t uploader_fetch_ota_manifest(char *out, size_t out_size)
{
    if (out == NULL || out_size == 0 || s.task == NULL) return ESP_ERR_INVALID_STATE;
    char request[CLOUD_REQUEST_MAX];
    if (!cloud_build_ota_request(&s.identity, request, sizeof(request))) {
        return ESP_ERR_INVALID_SIZE;
    }
    cloud_response_t *response = heap_caps_malloc(sizeof(*response), MALLOC_CAP_8BIT);
    if (response == NULL) return ESP_ERR_NO_MEM;
    esp_err_t error = cloud_post(s.cloud.cloud_url, request, response);
    if (error == ESP_OK && (!response->complete || !response->json ||
                            response->length >= out_size)) {
        error = ESP_FAIL;
    }
    if (error == ESP_OK) memcpy(out, response->body, response->length + 1);
    free(response);
    return error;
}

void uploader_pause(void)
{
    atomic_store(&s.paused, true);
    cloud_client_lock(); /* waits for the request in flight, then blocks new ones */
}

void uploader_resume(void)
{
    cloud_client_unlock();
    atomic_store(&s.paused, false);
    wake();
}
