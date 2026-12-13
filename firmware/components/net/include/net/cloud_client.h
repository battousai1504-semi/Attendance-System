#pragma once

/* One authenticated JSON POST to the Apps Script web app, following its
 * single redirect to script.googleusercontent.com. TLS uses the embedded
 * Google roots only: the full Mozilla bundle exhausts heap while the camera
 * and face models are loaded. One request runs at a time. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define CLOUD_RESPONSE_MAX 1024

typedef struct {
    char body[CLOUD_RESPONSE_MAX];
    size_t length;
    int http_status;
    uint32_t latency_ms;
    bool json;       /* Content-Type was application/json */
    bool complete;   /* body fits and the redirect target was trusted */
} cloud_response_t;

/* Call once at boot, before any other function here. */
esp_err_t cloud_client_init(void);

/* Returns ESP_OK when an HTTP response was received (check it yourself). */
esp_err_t cloud_post(const char *url, const char *json, cloud_response_t *response);

/* Hold/release the single request slot around a long OTA download. */
void cloud_client_lock(void);
void cloud_client_unlock(void);
