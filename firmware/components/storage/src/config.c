#include <stdlib.h>
#include <string.h>

#include "platform/crc32.h"
#include "storage/config.h"

/* v3 compatibility: these sizes are the on-flash layout. */
_Static_assert(sizeof(config_values_t) == 641, "config_values_t layout changed");
_Static_assert(sizeof(config_record_t) == 660, "config_record_t layout changed");
_Static_assert(offsetof(config_record_t, values) == 12, "config_record_t layout changed");
_Static_assert(offsetof(config_record_t, checksum) == 656, "config_record_t layout changed");

#define CONFIG_NAMESPACE "device_cfg"
#define ACTIVE_KEY       "active"

static const char *slot_key(uint8_t slot)
{
    return slot == 0 ? "slot_a" : "slot_b";
}

/* ---- pure codec ---- */

static bool terminated(const char *value, size_t capacity, size_t *length)
{
    const char *end = memchr(value, '\0', capacity);
    if (end == NULL) return false;
    *length = (size_t)(end - value);
    return true;
}

static bool printable(const char *value, size_t length, bool allow_space)
{
    for (size_t i = 0; i < length; i++) {
        const unsigned char c = (unsigned char)value[i];
        if (c < 0x20 || c == 0x7f || (!allow_space && c == ' ')) return false;
    }
    return true;
}

static bool valid_device_id(const char *value, size_t length)
{
    if (length == 0) return false;
    for (size_t i = 0; i < length; i++) {
        const char c = value[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                        c == ':' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool config_values_valid(const config_values_t *values)
{
    if (values == NULL) return false;
    size_t ssid, password, url, device_id, secret;
    if (!terminated(values->wifi_ssid, sizeof(values->wifi_ssid), &ssid) ||
        !terminated(values->wifi_password, sizeof(values->wifi_password), &password) ||
        !terminated(values->cloud_url, sizeof(values->cloud_url), &url) ||
        !terminated(values->device_id, sizeof(values->device_id), &device_id) ||
        !terminated(values->device_secret, sizeof(values->device_secret), &secret)) {
        return false;
    }
    if (ssid == 0 || (password > 0 && password < 8) || secret < CONFIG_SECRET_MIN) {
        return false;
    }
    static const char prefix[] = "https://script.google.com/macros/s/";
    static const char suffix[] = "/exec";
    if (url <= sizeof(prefix) - 1 + sizeof(suffix) - 1 ||
        strncmp(values->cloud_url, prefix, sizeof(prefix) - 1) != 0 ||
        strcmp(values->cloud_url + url - (sizeof(suffix) - 1), suffix) != 0 ||
        strstr(values->cloud_url, "YOUR_DEPLOYMENT_ID") != NULL ||
        strstr(values->device_secret, "replace-with") != NULL) {
        return false;
    }
    return printable(values->wifi_ssid, ssid, true) &&
           printable(values->wifi_password, password, true) &&
           printable(values->cloud_url, url, false) &&
           valid_device_id(values->device_id, device_id) &&
           printable(values->device_secret, secret, true);
}

static uint32_t record_checksum(const config_record_t *record)
{
    return crc32_compute(record, offsetof(config_record_t, checksum));
}

bool config_record_prepare(const config_values_t *values, uint32_t generation,
                           config_record_t *record)
{
    if (record == NULL || generation == 0 || !config_values_valid(values)) return false;
    memset(record, 0, sizeof(*record));
    record->magic = CONFIG_MAGIC;
    record->schema_version = CONFIG_SCHEMA_VERSION;
    record->payload_size = sizeof(record->values);
    record->generation = generation;
    record->values = *values;
    record->checksum = record_checksum(record);
    return true;
}

bool config_record_valid(const config_record_t *record)
{
    return record != NULL && record->magic == CONFIG_MAGIC &&
           record->schema_version == CONFIG_SCHEMA_VERSION &&
           record->payload_size == sizeof(record->values) &&
           record->generation != 0 &&
           config_values_valid(&record->values) &&
           record->checksum == record_checksum(record);
}

uint8_t config_choose_slot(uint8_t requested_slot,
                           bool a_valid, uint32_t a_generation,
                           bool b_valid, uint32_t b_generation)
{
    if (requested_slot == 0 && a_valid) return 0;
    if (requested_slot == 1 && b_valid) return 1;
    if (a_valid && b_valid) return b_generation > a_generation ? 1 : 0;
    if (a_valid) return 0;
    if (b_valid) return 1;
    return CONFIG_SLOT_NONE;
}

/* ---- store ---- */

typedef struct {
    bool valid[2];
    config_record_t record[2];
    uint8_t selected;
} snapshot_t;

static esp_err_t snapshot_load(const kv_t *kv, snapshot_t *snapshot)
{
    memset(snapshot, 0, sizeof(*snapshot));
    uint8_t requested = CONFIG_SLOT_NONE;
    const esp_err_t active = kv->get_u8(kv->context, CONFIG_NAMESPACE, ACTIVE_KEY, &requested);
    if (active != ESP_OK && active != ESP_ERR_NOT_FOUND) return active;
    for (uint8_t slot = 0; slot < 2; slot++) {
        size_t size = sizeof(snapshot->record[slot]);
        const esp_err_t error = kv->get_blob(kv->context, CONFIG_NAMESPACE, slot_key(slot),
                                             &snapshot->record[slot], &size);
        snapshot->valid[slot] = error == ESP_OK && size == sizeof(config_record_t) &&
                                config_record_valid(&snapshot->record[slot]);
    }
    snapshot->selected = config_choose_slot(requested,
                                            snapshot->valid[0], snapshot->record[0].generation,
                                            snapshot->valid[1], snapshot->record[1].generation);
    return ESP_OK;
}

static void fill_status(const snapshot_t *snapshot, config_status_t *status)
{
    if (status == NULL) return;
    memset(status, 0, sizeof(*status));
    status->active_slot = snapshot->selected;
    if (snapshot->selected == CONFIG_SLOT_NONE) return;
    status->configured = true;
    status->generation = snapshot->record[snapshot->selected].generation;
    status->rollback_available = snapshot->valid[1 - snapshot->selected];
}

/* The snapshot holds two 660-byte records; keep it off small task stacks
 * (v3 overflowed the 4 KiB HTTP server stack this way). */
static snapshot_t *snapshot_new(void)
{
    return calloc(1, sizeof(snapshot_t));
}

esp_err_t config_load(const kv_t *kv, config_values_t *values, config_status_t *status)
{
    if (kv == NULL || values == NULL) return ESP_ERR_INVALID_ARG;
    if (status != NULL) {
        memset(status, 0, sizeof(*status));
        status->active_slot = CONFIG_SLOT_NONE;
    }
    snapshot_t *snapshot = snapshot_new();
    if (snapshot == NULL) return ESP_ERR_NO_MEM;
    esp_err_t error = snapshot_load(kv, snapshot);
    if (error == ESP_OK) {
        fill_status(snapshot, status);
        if (snapshot->selected == CONFIG_SLOT_NONE) {
            error = ESP_ERR_NOT_FOUND;
        } else {
            *values = snapshot->record[snapshot->selected].values;
        }
    }
    free(snapshot);
    return error;
}

esp_err_t config_save(const kv_t *kv, const config_values_t *values, config_status_t *status)
{
    if (kv == NULL || !config_values_valid(values)) return ESP_ERR_INVALID_ARG;
    snapshot_t *snapshot = snapshot_new();
    config_record_t *candidate = malloc(sizeof(config_record_t));
    config_record_t *verify = malloc(sizeof(config_record_t));
    esp_err_t error = ESP_OK;
    if (snapshot == NULL || candidate == NULL || verify == NULL) {
        error = ESP_ERR_NO_MEM;
        goto done;
    }
    error = snapshot_load(kv, snapshot);
    if (error != ESP_OK) goto done;

    const uint8_t current = snapshot->selected;
    if (current != CONFIG_SLOT_NONE && snapshot->record[current].generation == UINT32_MAX) {
        error = ESP_ERR_INVALID_STATE;
        goto done;
    }
    const uint8_t target = current == 0 ? 1 : 0;
    const uint32_t generation =
        current == CONFIG_SLOT_NONE ? 1 : snapshot->record[current].generation + 1;
    if (!config_record_prepare(values, generation, candidate)) {
        error = ESP_ERR_INVALID_ARG;
        goto done;
    }
    error = kv->set_blob(kv->context, CONFIG_NAMESPACE, slot_key(target),
                         candidate, sizeof(*candidate));
    if (error != ESP_OK) goto done;

    size_t size = sizeof(*verify);
    error = kv->get_blob(kv->context, CONFIG_NAMESPACE, slot_key(target), verify, &size);
    if (error != ESP_OK || size != sizeof(*verify) || !config_record_valid(verify)) {
        error = ESP_FAIL;
        goto done;
    }
    /* Only now does the new slot become authoritative. */
    error = kv->set_u8(kv->context, CONFIG_NAMESPACE, ACTIVE_KEY, target);
    if (error == ESP_OK) error = snapshot_load(kv, snapshot);
    if (error == ESP_OK) fill_status(snapshot, status);

done:
    free(snapshot);
    free(candidate);
    free(verify);
    return error;
}

esp_err_t config_rollback(const kv_t *kv, config_status_t *status)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    snapshot_t *snapshot = snapshot_new();
    if (snapshot == NULL) return ESP_ERR_NO_MEM;
    esp_err_t error = snapshot_load(kv, snapshot);
    if (error == ESP_OK && snapshot->selected == CONFIG_SLOT_NONE) error = ESP_ERR_NOT_FOUND;
    if (error == ESP_OK) {
        const uint8_t previous = 1U - snapshot->selected;
        if (!snapshot->valid[previous]) {
            error = ESP_ERR_NOT_FOUND;
        } else {
            error = kv->set_u8(kv->context, CONFIG_NAMESPACE, ACTIVE_KEY, previous);
            if (error == ESP_OK) {
                snapshot->selected = previous;
                fill_status(snapshot, status);
            }
        }
    }
    free(snapshot);
    return error;
}

esp_err_t config_erase(const kv_t *kv)
{
    if (kv == NULL) return ESP_ERR_INVALID_ARG;
    return kv->erase_all(kv->context, CONFIG_NAMESPACE);
}
