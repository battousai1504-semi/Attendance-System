#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"

#include "class_roster.h"

#define ROSTER_FILE      "/spiffs/class_roster.txt"
#define ROSTER_TEMP_FILE "/spiffs/class_roster.tmp"
#define ROSTER_MAX_BYTES 8192

static const char *TAG = "class_roster";
static class_roster_t s_roster;

static esp_err_t load_file(const char *path, class_roster_t *out)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) return ESP_ERR_NOT_FOUND;
    char *buffer = malloc(ROSTER_MAX_BYTES + 1);
    if (buffer == NULL) {
        fclose(file);
        return ESP_ERR_NO_MEM;
    }
    const size_t length = fread(buffer, 1, ROSTER_MAX_BYTES + 1, file);
    fclose(file);
    esp_err_t result = ESP_OK;
    if (length > ROSTER_MAX_BYTES) {
        result = ESP_ERR_INVALID_SIZE;
    } else {
        size_t line = 0;
        const class_roster_error_t error =
            class_roster_parse(buffer, length, out, &line);
        if (error != CLASS_ROSTER_OK) {
            ESP_LOGE(TAG, "Stored roster %s is invalid: %s at line %u",
                     path, class_roster_error_code(error), (unsigned)line);
            result = ESP_ERR_INVALID_STATE;
        }
    }
    free(buffer);
    return result;
}

esp_err_t class_roster_init(void)
{
    memset(&s_roster, 0, sizeof(s_roster));
    esp_err_t error = load_file(ROSTER_FILE, &s_roster);
    if (error == ESP_ERR_NOT_FOUND) {
        /* A power loss between remove() and rename() leaves only the
         * fully-synced temporary copy. */
        error = load_file(ROSTER_TEMP_FILE, &s_roster);
        if (error == ESP_OK && rename(ROSTER_TEMP_FILE, ROSTER_FILE) == 0) {
            ESP_LOGW(TAG, "Recovered roster from interrupted replace");
        }
    }
    if (error == ESP_ERR_NOT_FOUND) {
        ESP_LOGI(TAG, "No class roster loaded; manual name entry mode");
        return ESP_OK;
    }
    if (error != ESP_OK) {
        memset(&s_roster, 0, sizeof(s_roster));
        return error;
    }
    ESP_LOGI(TAG, "Class roster ready: %u students", (unsigned)s_roster.count);
    return ESP_OK;
}

int class_roster_count(void)
{
    return s_roster.count;
}

bool class_roster_get(uint16_t id, class_roster_entry_t *out)
{
    const class_roster_entry_t *entry = class_roster_find(&s_roster, id);
    if (entry == NULL) return false;
    if (out != NULL) *out = *entry;
    return true;
}

bool class_roster_get_at(int index, class_roster_entry_t *out)
{
    if (index < 0 || index >= s_roster.count || out == NULL) return false;
    *out = s_roster.entries[index];
    return true;
}

static esp_err_t write_synced(const char *path, const char *text, size_t length)
{
    FILE *file = fopen(path, "w");
    if (file == NULL) return ESP_FAIL;
    bool failed = fwrite(text, 1, length, file) != length;
    if (!failed && (fflush(file) != 0 || fsync(fileno(file)) != 0)) failed = true;
    if (fclose(file) != 0) failed = true;
    return failed ? ESP_FAIL : ESP_OK;
}

esp_err_t class_roster_replace(const char *text, size_t length,
                               class_roster_error_t *parse_error,
                               size_t *error_line)
{
    if (parse_error != NULL) *parse_error = CLASS_ROSTER_OK;
    if (error_line != NULL) *error_line = 0;
    if (text == NULL || length > ROSTER_MAX_BYTES) return ESP_ERR_INVALID_SIZE;

    class_roster_t *candidate = malloc(sizeof(*candidate));
    char *canonical = malloc(ROSTER_MAX_BYTES + 1);
    esp_err_t result = ESP_OK;
    if (candidate == NULL || canonical == NULL) {
        result = ESP_ERR_NO_MEM;
        goto done;
    }
    const class_roster_error_t error =
        class_roster_parse(text, length, candidate, error_line);
    if (error != CLASS_ROSTER_OK) {
        if (parse_error != NULL) *parse_error = error;
        result = ESP_ERR_INVALID_ARG;
        goto done;
    }
    const size_t canonical_length =
        class_roster_serialize(candidate, canonical, ROSTER_MAX_BYTES + 1);
    if (canonical_length > ROSTER_MAX_BYTES) {
        result = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    result = write_synced(ROSTER_TEMP_FILE, canonical, canonical_length);
    if (result == ESP_OK) {
        remove(ROSTER_FILE);
        if (rename(ROSTER_TEMP_FILE, ROSTER_FILE) != 0) result = ESP_FAIL;
    }
    if (result == ESP_OK) {
        s_roster = *candidate;
        ESP_LOGI(TAG, "Class roster replaced: %u students",
                 (unsigned)s_roster.count);
    } else {
        ESP_LOGE(TAG, "Cannot persist class roster");
    }

done:
    free(candidate);
    free(canonical);
    return result;
}
