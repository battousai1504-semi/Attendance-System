#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "net/protocol.h"
#include "platform/text.h"

typedef struct {
    char *out;
    size_t size;
    size_t length;
    bool ok;
} json_t;

static void put_raw(json_t *json, const char *format, ...)
{
    if (!json->ok) return;
    va_list args;
    va_start(args, format);
    const int written = vsnprintf(json->out + json->length, json->size - json->length,
                                  format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= json->size - json->length) {
        json->ok = false;
        return;
    }
    json->length += (size_t)written;
}

static void put_string(json_t *json, const char *key, const char *value)
{
    put_raw(json, ",\"%s\":", key);
    if (json->ok) {
        json->ok = value != NULL &&
                   text_json_append_string(json->out, json->size, &json->length, value);
    }
}

static json_t begin(const cloud_identity_t *identity, const char *type, char *out, size_t size)
{
    json_t json = {.out = out, .size = size, .length = 0,
                   .ok = identity != NULL && out != NULL && size > 0};
    put_raw(&json, "{\"api_version\":%d,\"type\":\"%s\"", CLOUD_API_VERSION, type);
    if (json.ok) {
        put_string(&json, "device_id", identity->device_id);
        put_string(&json, "token", identity->device_secret);
        put_string(&json, "firmware_version", identity->firmware_version);
    }
    return json;
}

static bool finish(json_t *json)
{
    put_raw(json, "}");
    if (!json->ok && json->out != NULL && json->size > 0) json->out[0] = '\0';
    return json->ok;
}

static void put_event(json_t *json, const outbox_event_t *event)
{
    put_string(json, "event_id", event->event_id);
    put_raw(json, ",\"student_id\":%u", (unsigned)event->student_id);
    put_string(json, "name", event->name);
    put_string(json, "class", event->class_name);
    put_string(json, "timestamp", event->timestamp);
    put_raw(json, ",\"confidence_milli\":%ld", (long)event->confidence_milli);
}

bool cloud_build_attendance(const cloud_identity_t *identity, const outbox_event_t *event,
                            char *out, size_t out_size)
{
    if (!outbox_event_valid(event)) return false;
    json_t json = begin(identity, "attendance", out, out_size);
    put_event(&json, event);
    put_raw(&json, ",\"method\":\"FACE\",\"session_id\":\"\"");
    return finish(&json);
}

int cloud_build_batch(const cloud_identity_t *identity, const outbox_event_t *events, int count,
                      int waiting, char *out, size_t out_size)
{
    static const size_t ending = sizeof("],\"pending_events\":2147483647}");
    if (out_size <= ending) return 0;
    json_t json = begin(identity, "attendance_batch", out, out_size - ending);
    put_raw(&json, ",\"events\":[");
    if (!json.ok) return 0;
    int packed = 0;
    for (; packed < count && packed < CLOUD_BATCH_EVENTS; packed++) {
        const size_t before = json.length;
        put_raw(&json, "%s{\"method\":\"FACE\"", packed == 0 ? "" : ",");
        put_event(&json, &events[packed]);
        put_raw(&json, "}");
        if (!json.ok || !outbox_event_valid(&events[packed])) {
            json.length = before;
            json.ok = true;
            break;
        }
    }
    if (packed == 0) return 0;
    json.size = out_size;
    put_raw(&json, "],\"pending_events\":%d", waiting > packed ? waiting - packed : 0);
    return finish(&json) ? packed : 0;
}

bool cloud_build_heartbeat(const cloud_identity_t *identity, const cloud_heartbeat_t *heartbeat,
                           char *out, size_t out_size)
{
    if (heartbeat == NULL || heartbeat->rssi < -127 || heartbeat->rssi > 0) return false;
    json_t json = begin(identity, "heartbeat", out, out_size);
    put_raw(&json,
            ",\"uptime_seconds\":%lu,\"rssi\":%d,\"free_heap\":%lu,\"free_psram\":%lu,"
            "\"pending_events\":%lu,\"sync_latency_ms\":%lu,\"consecutive_failures\":%lu",
            (unsigned long)heartbeat->uptime_s, heartbeat->rssi,
            (unsigned long)heartbeat->free_heap, (unsigned long)heartbeat->free_psram,
            (unsigned long)heartbeat->pending_events, (unsigned long)heartbeat->sync_latency_ms,
            (unsigned long)heartbeat->consecutive_failures);
    put_string(&json, "last_error", heartbeat->last_error == NULL ? "" : heartbeat->last_error);
    return finish(&json);
}

bool cloud_build_ota_request(const cloud_identity_t *identity, char *out, size_t out_size)
{
    json_t json = begin(identity, "ota_manifest", out, out_size);
    return finish(&json);
}

bool cloud_response_accepts(const char *body, const char *key, const char *value)
{
    if (body == NULL || key == NULL || value == NULL) return false;
    char echo[128];
    const int written = snprintf(echo, sizeof(echo), "\"%s\":\"%s\"", key, value);
    return written > 0 && (size_t)written < sizeof(echo) &&
           strstr(body, "\"ok\":true") != NULL && strstr(body, echo) != NULL;
}

cloud_failure_t cloud_classify_failure(bool transport_failed, int http_status, const char *body)
{
    if (transport_failed || http_status == 408 || http_status == 429 || http_status >= 500 ||
        (body != NULL && strstr(body, "\"retryable\":true") != NULL)) {
        return CLOUD_RETRY;
    }
    return CLOUD_DEFER;
}

uint32_t cloud_backoff_ms(uint32_t consecutive_failures, uint32_t random)
{
    if (consecutive_failures == 0) return 0;
    uint32_t delay = CLOUD_BACKOFF_BASE_MS;
    for (uint32_t step = 1; step < consecutive_failures && delay < CLOUD_BACKOFF_MAX_MS; step++) {
        delay = delay >= CLOUD_BACKOFF_MAX_MS / 2 ? CLOUD_BACKOFF_MAX_MS : delay * 2;
    }
    const uint32_t quarter = delay / 4;
    const uint32_t jittered = delay - quarter + random % (2 * quarter + 1);
    return jittered > CLOUD_BACKOFF_MAX_MS ? CLOUD_BACKOFF_MAX_MS : jittered;
}
