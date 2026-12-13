#pragma once

/* Background task that drains the upload outbox and sends a heartbeat every
 * minute. Runs on core 1 so slow TLS never starves the camera on core 0. */

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"
#include "storage/config.h"
#include "storage/outbox.h"

typedef struct {
    const char *cloud_url;
    const char *device_secret;
    const char *device_id;
    const char *firmware_version;
    const char *data_dir; /* holds the outbox */
} uploader_config_t;

/* Opens the outbox and starts the task. Strings are copied. */
esp_err_t uploader_start(const uploader_config_t *config);

/* attendance_stage_fn: persists the event and wakes the task. */
esp_err_t uploader_stage(void *context, const outbox_event_t *event);

int uploader_pending(void);

/* Sends one authenticated heartbeat with other settings, to check them
 * before they are saved. */
bool uploader_probe(const config_values_t *config, const char *firmware_version);

/* Authenticated OTA manifest JSON for the ota component. */
esp_err_t uploader_fetch_ota_manifest(char *out, size_t out_size);

/* Exclusive network use during an OTA download: pause waits for the request
 * in flight and blocks new ones until resume. Always pair them. */
void uploader_pause(void);
void uploader_resume(void);
