#pragma once

/* Durable FIFO of attendance events waiting for cloud upload.
 *
 * An event is written here *before* the robot greets the student, and is
 * removed only after the cloud acknowledges its event_id, so a power loss
 * never drops an event. File <dir>/upload_outbox.bin holds v2 records
 * (header + event + CRC-32); v1 records (no CRC) from early v3 builds are
 * read and rewritten as v2. A corrupt byte range is skipped, never fatal.
 *
 * Not thread-safe: the owner serialises access. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/file_util.h"

#define OUTBOX_EVENT_ID_SIZE  48
#define OUTBOX_DEVICE_ID_SIZE 32
#define OUTBOX_MAGIC          0x4154544EU
#define OUTBOX_VERSION_V1     1U
#define OUTBOX_VERSION_V2     2U

/* Byte layout identical to v3 upload_record_t. */
typedef struct {
    char event_id[OUTBOX_EVENT_ID_SIZE];
    char device_id[OUTBOX_DEVICE_ID_SIZE];
    uint16_t student_id;
    char name[48];
    char class_name[16];
    char timestamp[24]; /* "YYYY-MM-DD HH:MM:SS" */
    int32_t confidence_milli; /* similarity x 1000 */
} outbox_event_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t record_size;
} outbox_header_t;

#define OUTBOX_V1_SIZE (sizeof(outbox_header_t) + sizeof(outbox_event_t))
#define OUTBOX_V2_SIZE (OUTBOX_V1_SIZE + sizeof(uint32_t))

typedef enum {
    OUTBOX_DECODE_OK,
    OUTBOX_DECODE_NEED_MORE,
    OUTBOX_DECODE_INVALID,
} outbox_decode_t;

/* ---- pure codec ---- */
bool outbox_event_valid(const outbox_event_t *event);
bool outbox_encode(const outbox_event_t *event, uint8_t out[OUTBOX_V2_SIZE]);
/* *consumed is how far to advance on OK or INVALID (1 for a bad header,
 * so a scan resynchronises byte by byte). *legacy is set for v1. */
outbox_decode_t outbox_decode(const uint8_t *buffer, size_t length, outbox_event_t *event,
                              size_t *consumed, bool *legacy);

/* ---- store ---- */
typedef struct {
    char path[FILE_PATH_MAX];
    char temp_path[FILE_PATH_MAX];
    char backup_path[FILE_PATH_MAX];
    int count;
    int capacity;
} outbox_t;

/* Recovers an interrupted compaction, rewrites legacy/corrupt files as
 * clean v2 and counts the pending events. */
esp_err_t outbox_open(outbox_t *outbox, const char *dir, int capacity);
/* ESP_ERR_NO_MEM when capacity is reached. */
esp_err_t outbox_append(outbox_t *outbox, const outbox_event_t *event);
/* Copies up to max of the oldest events, in order; returns how many. */
int outbox_peek(const outbox_t *outbox, outbox_event_t *events, int max);
/* Removes the oldest count events, the last of which must carry last_event_id. */
esp_err_t outbox_pop(outbox_t *outbox, int count, const char *last_event_id);
int outbox_count(const outbox_t *outbox);
