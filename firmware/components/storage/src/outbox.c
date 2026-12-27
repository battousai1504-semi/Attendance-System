#include <stdio.h>
#include <string.h>

#include "platform/crc32.h"
#include "storage/outbox.h"

_Static_assert(sizeof(outbox_event_t) == 176, "outbox_event_t layout changed");
_Static_assert(sizeof(outbox_header_t) == 8, "outbox_header_t layout changed");

/* ---- pure codec ---- */

static bool terminated(const char *value, size_t size)
{
    return memchr(value, '\0', size) != NULL;
}

bool outbox_event_valid(const outbox_event_t *event)
{
    return event != NULL &&
           terminated(event->event_id, sizeof(event->event_id)) &&
           terminated(event->device_id, sizeof(event->device_id)) &&
           terminated(event->name, sizeof(event->name)) &&
           terminated(event->class_name, sizeof(event->class_name)) &&
           terminated(event->timestamp, sizeof(event->timestamp)) &&
           event->event_id[0] != '\0' && event->device_id[0] != '\0' &&
           event->student_id != 0 && event->name[0] != '\0' &&
           event->timestamp[0] != '\0' &&
           event->confidence_milli >= 0 && event->confidence_milli <= 1000;
}

/* Covers version, record_size and the event (not the magic), as v3 did. */
static uint32_t record_checksum(const outbox_header_t *header, const outbox_event_t *event)
{
    uint32_t state = CRC32_INIT;
    state = crc32_update(state, &header->version, sizeof(header->version));
    state = crc32_update(state, &header->record_size, sizeof(header->record_size));
    state = crc32_update(state, event, sizeof(*event));
    return crc32_final(state);
}

static size_t encoded_size(uint16_t version)
{
    if (version == OUTBOX_VERSION_V1) return OUTBOX_V1_SIZE;
    if (version == OUTBOX_VERSION_V2) return OUTBOX_V2_SIZE;
    return 0;
}

bool outbox_encode(const outbox_event_t *event, uint8_t out[OUTBOX_V2_SIZE])
{
    if (!outbox_event_valid(event) || out == NULL) return false;
    const outbox_header_t header = {
        .magic = OUTBOX_MAGIC,
        .version = OUTBOX_VERSION_V2,
        .record_size = sizeof(outbox_event_t),
    };
    const uint32_t checksum = record_checksum(&header, event);
    memcpy(out, &header, sizeof(header));
    memcpy(out + sizeof(header), event, sizeof(*event));
    memcpy(out + sizeof(header) + sizeof(*event), &checksum, sizeof(checksum));
    return true;
}

outbox_decode_t outbox_decode(const uint8_t *buffer, size_t length, outbox_event_t *event,
                              size_t *consumed, bool *legacy)
{
    if (consumed != NULL) *consumed = 0;
    if (legacy != NULL) *legacy = false;
    if (buffer == NULL || event == NULL) return OUTBOX_DECODE_INVALID;
    if (length < sizeof(outbox_header_t)) return OUTBOX_DECODE_NEED_MORE;

    outbox_header_t header;
    memcpy(&header, buffer, sizeof(header));
    const size_t expected = encoded_size(header.version);
    if (header.magic != OUTBOX_MAGIC || expected == 0 ||
        header.record_size != sizeof(outbox_event_t)) {
        if (consumed != NULL) *consumed = 1;
        return OUTBOX_DECODE_INVALID;
    }
    if (length < expected) return OUTBOX_DECODE_NEED_MORE;
    if (consumed != NULL) *consumed = expected;

    outbox_event_t decoded;
    memcpy(&decoded, buffer + sizeof(header), sizeof(decoded));
    if (header.version == OUTBOX_VERSION_V2) {
        uint32_t stored;
        memcpy(&stored, buffer + sizeof(header) + sizeof(decoded), sizeof(stored));
        if (stored != record_checksum(&header, &decoded)) return OUTBOX_DECODE_INVALID;
    }
    if (!outbox_event_valid(&decoded)) return OUTBOX_DECODE_INVALID;
    *event = decoded;
    if (legacy != NULL) *legacy = header.version == OUTBOX_VERSION_V1;
    return OUTBOX_DECODE_OK;
}

/* ---- store ---- */

typedef struct {
    bool legacy;
    bool corrupt;
} scan_flags_t;

/* Reads the next valid event, skipping corrupt ranges. */
static bool read_next(FILE *file, outbox_event_t *event, scan_flags_t *flags)
{
    while (true) {
        const long start = ftell(file);
        if (start < 0) {
            flags->corrupt = true;
            return false;
        }
        uint8_t buffer[OUTBOX_V2_SIZE];
        const size_t got = fread(buffer, 1, sizeof(buffer), file);
        if (got == 0) return false;

        size_t consumed = 0;
        bool legacy = false;
        const outbox_decode_t result = outbox_decode(buffer, got, event, &consumed, &legacy);
        if (result == OUTBOX_DECODE_NEED_MORE) {
            flags->corrupt = true; /* truncated tail */
            return false;
        }
        if (fseek(file, start + (long)consumed, SEEK_SET) != 0) {
            flags->corrupt = true;
            return false;
        }
        if (result == OUTBOX_DECODE_OK) {
            if (legacy) flags->legacy = true;
            return true;
        }
        flags->corrupt = true;
    }
}

static bool write_event(FILE *file, const outbox_event_t *event)
{
    uint8_t buffer[OUTBOX_V2_SIZE];
    return outbox_encode(event, buffer) && fwrite(buffer, sizeof(buffer), 1, file) == 1;
}

static bool exists(const char *path)
{
    return file_size(path) >= 0;
}

static void recover_interrupted_compaction(const outbox_t *outbox)
{
    if (exists(outbox->path)) {
        remove(outbox->temp_path);
        remove(outbox->backup_path);
        return;
    }
    if (rename(outbox->temp_path, outbox->path) == 0) {
        remove(outbox->backup_path);
        return;
    }
    rename(outbox->backup_path, outbox->path);
}

/* Rewrites the file keeping the valid events after the first `skip`. */
static esp_err_t rewrite(const outbox_t *outbox, int skip, int *kept)
{
    FILE *source = fopen(outbox->path, "rb");
    if (source == NULL) return ESP_ERR_NOT_FOUND;
    FILE *target = fopen(outbox->temp_path, "wb");
    if (target == NULL) {
        fclose(source);
        return ESP_FAIL;
    }
    outbox_event_t event;
    scan_flags_t flags = {0};
    int index = 0;
    int retained = 0;
    while (read_next(source, &event, &flags)) {
        if (index++ < skip) continue;
        if (!write_event(target, &event)) {
            fclose(source);
            fclose(target);
            remove(outbox->temp_path);
            return ESP_FAIL;
        }
        retained++;
    }
    fclose(source);
    if (file_sync_close(target) != ESP_OK) {
        remove(outbox->temp_path);
        return ESP_FAIL;
    }
    remove(outbox->backup_path);
    if (rename(outbox->path, outbox->backup_path) != 0 ||
        rename(outbox->temp_path, outbox->path) != 0) {
        recover_interrupted_compaction(outbox);
        return ESP_FAIL;
    }
    remove(outbox->backup_path);
    if (kept != NULL) *kept = retained;
    return ESP_OK;
}

static int count_events(const outbox_t *outbox, scan_flags_t *flags)
{
    FILE *file = fopen(outbox->path, "rb");
    if (file == NULL) return 0;
    outbox_event_t event;
    int count = 0;
    while (read_next(file, &event, flags)) count++;
    fclose(file);
    return count;
}

esp_err_t outbox_open(outbox_t *outbox, const char *dir, int capacity)
{
    if (outbox == NULL || dir == NULL || capacity <= 0) return ESP_ERR_INVALID_ARG;
    memset(outbox, 0, sizeof(*outbox));
    file_join(outbox->path, dir, "upload_outbox.bin");
    file_join(outbox->temp_path, dir, "upload_outbox.tmp");
    file_join(outbox->backup_path, dir, "upload_outbox.bak");
    outbox->capacity = capacity;
    recover_interrupted_compaction(outbox);

    scan_flags_t flags = {0};
    outbox->count = count_events(outbox, &flags);
    if (flags.legacy || flags.corrupt) {
        int kept = outbox->count;
        /* A failed repair is not fatal: valid events still upload. */
        if (rewrite(outbox, 0, &kept) == ESP_OK) outbox->count = kept;
    }
    return ESP_OK;
}

esp_err_t outbox_append(outbox_t *outbox, const outbox_event_t *event)
{
    if (outbox == NULL || !outbox_event_valid(event)) return ESP_ERR_INVALID_ARG;
    if (outbox->count >= outbox->capacity) return ESP_ERR_NO_MEM;
    FILE *file = fopen(outbox->path, "ab");
    if (file == NULL) return ESP_FAIL;
    if (!write_event(file, event)) {
        fclose(file);
        return ESP_FAIL;
    }
    const esp_err_t error = file_sync_close(file);
    if (error == ESP_OK) outbox->count++;
    return error;
}

int outbox_peek(const outbox_t *outbox, outbox_event_t *events, int max)
{
    if (outbox == NULL || events == NULL) return 0;
    FILE *file = fopen(outbox->path, "rb");
    if (file == NULL) return 0;
    scan_flags_t flags = {0};
    int count = 0;
    while (count < max && read_next(file, &events[count], &flags)) count++;
    fclose(file);
    return count;
}

esp_err_t outbox_pop(outbox_t *outbox, int count, const char *last_event_id)
{
    if (outbox == NULL || count < 1 || last_event_id == NULL) return ESP_ERR_INVALID_ARG;
    FILE *file = fopen(outbox->path, "rb");
    if (file == NULL) return ESP_ERR_NOT_FOUND;
    outbox_event_t event;
    scan_flags_t flags = {0};
    int seen = 0;
    while (seen < count && read_next(file, &event, &flags)) seen++;
    fclose(file);
    if (seen < count || strcmp(event.event_id, last_event_id) != 0) return ESP_ERR_INVALID_STATE;
    int kept = 0;
    const esp_err_t error = rewrite(outbox, count, &kept);
    if (error == ESP_OK) outbox->count = kept;
    return error;
}

int outbox_count(const outbox_t *outbox)
{
    return outbox == NULL ? 0 : outbox->count;
}
