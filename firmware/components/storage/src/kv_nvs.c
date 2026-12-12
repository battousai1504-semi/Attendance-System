#include "nvs.h"

#include "storage/kv.h"

static esp_err_t normalize(esp_err_t error)
{
    return error == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : error;
}

static esp_err_t open_ns(const char *ns, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    return normalize(nvs_open(ns, mode, handle));
}

static esp_err_t finish_write(nvs_handle_t handle, esp_err_t error)
{
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    return normalize(error);
}

static esp_err_t get_blob(void *context, const char *ns, const char *key, void *out, size_t *size)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READONLY, &handle);
    if (error != ESP_OK) return error;
    error = nvs_get_blob(handle, key, out, size);
    nvs_close(handle);
    return normalize(error);
}

static esp_err_t set_blob(void *context, const char *ns, const char *key, const void *data, size_t size)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READWRITE, &handle);
    if (error != ESP_OK) return error;
    return finish_write(handle, nvs_set_blob(handle, key, data, size));
}

static esp_err_t get_u8(void *context, const char *ns, const char *key, uint8_t *out)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READONLY, &handle);
    if (error != ESP_OK) return error;
    error = nvs_get_u8(handle, key, out);
    nvs_close(handle);
    return normalize(error);
}

static esp_err_t set_u8(void *context, const char *ns, const char *key, uint8_t value)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READWRITE, &handle);
    if (error != ESP_OK) return error;
    return finish_write(handle, nvs_set_u8(handle, key, value));
}

static esp_err_t get_str(void *context, const char *ns, const char *key, char *out, size_t *size)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READONLY, &handle);
    if (error != ESP_OK) return error;
    error = nvs_get_str(handle, key, out, size);
    nvs_close(handle);
    return normalize(error);
}

static esp_err_t set_str(void *context, const char *ns, const char *key, const char *value)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READWRITE, &handle);
    if (error != ESP_OK) return error;
    return finish_write(handle, nvs_set_str(handle, key, value));
}

static esp_err_t erase_key(void *context, const char *ns, const char *key)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READWRITE, &handle);
    if (error == ESP_ERR_NOT_FOUND) return ESP_OK;
    if (error != ESP_OK) return error;
    error = nvs_erase_key(handle, key);
    if (error == ESP_ERR_NVS_NOT_FOUND) error = ESP_OK;
    return finish_write(handle, error);
}

static esp_err_t erase_all(void *context, const char *ns)
{
    (void)context;
    nvs_handle_t handle;
    esp_err_t error = open_ns(ns, NVS_READWRITE, &handle);
    if (error == ESP_ERR_NOT_FOUND) return ESP_OK;
    if (error != ESP_OK) return error;
    return finish_write(handle, nvs_erase_all(handle));
}

const kv_t *kv_nvs(void)
{
    static const kv_t store = {
        .context = NULL,
        .get_blob = get_blob, .set_blob = set_blob,
        .get_u8 = get_u8, .set_u8 = set_u8,
        .get_str = get_str, .set_str = set_str,
        .erase_key = erase_key, .erase_all = erase_all,
    };
    return &store;
}
