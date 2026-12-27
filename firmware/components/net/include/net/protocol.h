#pragma once

/* Cloud API v2 messages, as pure functions (see docs/api.md).
 *
 * Every request is an authenticated JSON POST. An attendance event is
 * acknowledged only when the JSON response has ok:true and echoes its
 * event_id; HTTP success alone never removes it from the outbox. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "storage/outbox.h"

#define CLOUD_API_VERSION     2
#define CLOUD_REQUEST_MAX     768
#define CLOUD_BATCH_EVENTS    20   /* the server accepts no more */
#define CLOUD_BATCH_MAX       8192
#define CLOUD_BACKOFF_BASE_MS 5000U
#define CLOUD_BACKOFF_MAX_MS  300000U

typedef struct {
    uint32_t uptime_s;
    int rssi;
    uint32_t free_heap;
    uint32_t free_psram;
    uint32_t pending_events;
    uint32_t sync_latency_ms;
    uint32_t consecutive_failures;
    const char *last_error;
} cloud_heartbeat_t;

typedef struct {
    const char *device_id;
    const char *device_secret;
    const char *firmware_version;
} cloud_identity_t;

bool cloud_build_attendance(const cloud_identity_t *identity, const outbox_event_t *event,
                            char *out, size_t out_size);
/* Up to CLOUD_BATCH_EVENTS check-ins in one request, acknowledged together by
 * "last_event_id". waiting counts all events in the outbox. Returns how many
 * of the first count events are in the request; 0 when none fitted. */
int cloud_build_batch(const cloud_identity_t *identity, const outbox_event_t *events, int count,
                      int waiting, char *out, size_t out_size);
bool cloud_build_heartbeat(const cloud_identity_t *identity, const cloud_heartbeat_t *heartbeat,
                           char *out, size_t out_size);
bool cloud_build_ota_request(const cloud_identity_t *identity, char *out, size_t out_size);

/* True when body is an accepted response ("ok":true) echoing "key":"value". */
bool cloud_response_accepts(const char *body, const char *key, const char *value);

typedef enum {
    CLOUD_RETRY, /* transient: retry with backoff */
    CLOUD_DEFER, /* rejected: retrying now cannot help */
} cloud_failure_t;

/* Transport errors, 408, 429, 5xx and "retryable":true are transient. */
cloud_failure_t cloud_classify_failure(bool transport_failed, int http_status, const char *body);

/* Exponential backoff from 5 s to 5 min with +/-25 % jitter. */
uint32_t cloud_backoff_ms(uint32_t consecutive_failures, uint32_t random);
