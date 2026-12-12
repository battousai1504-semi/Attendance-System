#include <unistd.h>

#include "storage/file_util.h"

void file_join(char out[FILE_PATH_MAX], const char *dir, const char *name)
{
    snprintf(out, FILE_PATH_MAX, "%s/%s", dir, name);
}

esp_err_t file_read_all(const char *path, void *buffer, size_t capacity, size_t *length)
{
    /* SPIFFS does not reliably set errno; like v3, a file that cannot be
     * opened is treated as absent. */
    FILE *file = fopen(path, "rb");
    if (file == NULL) return ESP_ERR_NOT_FOUND;
    const size_t read = fread(buffer, 1, capacity, file);
    const int failed = ferror(file);
    fclose(file);
    if (failed) return ESP_FAIL;
    if (length != NULL) *length = read;
    return ESP_OK;
}

esp_err_t file_sync_close(FILE *file)
{
    esp_err_t result = ESP_OK;
    if (fflush(file) != 0 || fsync(fileno(file)) != 0) result = ESP_FAIL;
    if (fclose(file) != 0) result = ESP_FAIL;
    return result;
}

esp_err_t file_write_synced(const char *path, const void *data, size_t length)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) return ESP_FAIL;
    if (length > 0 && fwrite(data, length, 1, file) != 1) {
        fclose(file);
        return ESP_FAIL;
    }
    return file_sync_close(file);
}

long file_size(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) return -1;
    long size = -1;
    if (fseek(file, 0, SEEK_END) == 0) size = ftell(file);
    fclose(file);
    return size;
}
