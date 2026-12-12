#pragma once

/* Namespaced key-value store. On the robot this is NVS (kv_nvs()); host
 * tests use an in-memory fake, so every store above it is testable on a PC.
 *
 * Every write is committed before it returns. A missing key is reported as
 * ESP_ERR_NOT_FOUND, and erase_key of a missing key succeeds. */

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct kv {
    void *context;
    /* *size is the buffer capacity on entry and the stored size on success. */
    esp_err_t (*get_blob)(void *context, const char *ns, const char *key, void *out, size_t *size);
    esp_err_t (*set_blob)(void *context, const char *ns, const char *key, const void *data, size_t size);
    esp_err_t (*get_u8)(void *context, const char *ns, const char *key, uint8_t *out);
    esp_err_t (*set_u8)(void *context, const char *ns, const char *key, uint8_t value);
    /* *size as for get_blob, including the terminator. */
    esp_err_t (*get_str)(void *context, const char *ns, const char *key, char *out, size_t *size);
    esp_err_t (*set_str)(void *context, const char *ns, const char *key, const char *value);
    esp_err_t (*erase_key)(void *context, const char *ns, const char *key);
    esp_err_t (*erase_all)(void *context, const char *ns);
} kv_t;

/* NVS-backed store. nvs_flash_init() must have succeeded. */
const kv_t *kv_nvs(void);
