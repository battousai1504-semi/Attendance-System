#include "harness.h"
#include "storage/file_util.h"
#include "storage/outbox.h"

static outbox_event_t make(const char *event_id, uint16_t student_id)
{
    outbox_event_t event;
    memset(&event, 0, sizeof(event));
    snprintf(event.event_id, sizeof(event.event_id), "%s", event_id);
    snprintf(event.device_id, sizeof(event.device_id), "robot-01");
    event.student_id = student_id;
    snprintf(event.name, sizeof(event.name), "Học sinh %u", student_id);
    snprintf(event.class_name, sizeof(event.class_name), "5A1");
    snprintf(event.timestamp, sizeof(event.timestamp), "2026-12-12 07:15:00");
    event.confidence_milli = 700;
    return event;
}

static long size_of(const char *dir)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/upload_outbox.bin", dir);
    return file_size(path);
}

void test_outbox(void)
{
    outbox_t outbox;
    outbox_event_t event;

    /* v2 file written by v3 firmware: two pending events, read in order. */
    const char *dir = test_temp_dir();
    test_copy_fixture("outbox_v2_two_records.bin", dir, "upload_outbox.bin");
    CHECK_INT(outbox_open(&outbox, dir, 500), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 2);
    CHECK_INT(outbox_peek(&outbox, &event, 1), 1);
    CHECK_STR(event.event_id, "1795682021-1-3aa81edb");
    CHECK_STR(event.name, "Lý Văn Tèo");
    CHECK_STR(event.timestamp, "2026-11-26 07:20:15");
    CHECK_INT(event.confidence_milli, 631);
    CHECK_INT(outbox_pop(&outbox, 1, "wrong-id"), ESP_ERR_INVALID_STATE);
    CHECK_INT(outbox_pop(&outbox, 1, "1795682021-1-3aa81edb"), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 1);
    CHECK_INT(outbox_peek(&outbox, &event, 1), 1);
    CHECK_STR(event.name, "Nguyễn Thị Ánh");
    CHECK_INT(event.student_id, 3);
    CHECK_INT(outbox_pop(&outbox, 1, "1795682037-3-716508b4"), ESP_OK);
    CHECK_INT(outbox_peek(&outbox, &event, 1), 0);

    /* v1 record (no CRC) is kept and rewritten as v2. */
    dir = test_temp_dir();
    test_copy_fixture("outbox_v1_one_record.bin", dir, "upload_outbox.bin");
    CHECK_INT(size_of(dir), OUTBOX_V1_SIZE);
    CHECK_INT(outbox_open(&outbox, dir, 500), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 1);
    CHECK_INT(size_of(dir), OUTBOX_V2_SIZE);
    CHECK_INT(outbox_peek(&outbox, &event, 1), 1);
    CHECK_STR(event.event_id, "1795682021-1-3aa81edb");

    /* Garbage before and a truncated record after a valid one. */
    dir = test_temp_dir();
    test_copy_fixture("outbox_corrupt_then_valid.bin", dir, "upload_outbox.bin");
    CHECK_INT(outbox_open(&outbox, dir, 500), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 1);
    CHECK_INT(size_of(dir), OUTBOX_V2_SIZE);
    CHECK_INT(outbox_peek(&outbox, &event, 1), 1);
    CHECK_STR(event.event_id, "1795682037-3-716508b4");

    /* Encode is byte-identical to v3. */
    uint8_t fixture[2 * OUTBOX_V2_SIZE];
    CHECK_INT(test_read_fixture("outbox_v2_two_records.bin", fixture, sizeof(fixture)),
              sizeof(fixture));
    outbox_event_t decoded;
    size_t consumed = 0;
    bool legacy = true;
    CHECK_INT(outbox_decode(fixture, sizeof(fixture), &decoded, &consumed, &legacy),
              OUTBOX_DECODE_OK);
    CHECK_INT(consumed, OUTBOX_V2_SIZE);
    CHECK(!legacy);
    uint8_t encoded[OUTBOX_V2_SIZE];
    CHECK(outbox_encode(&decoded, encoded));
    CHECK(memcmp(encoded, fixture, OUTBOX_V2_SIZE) == 0);
    fixture[20] ^= 0xff; /* inside the event: CRC must fail */
    CHECK_INT(outbox_decode(fixture, sizeof(fixture), &decoded, &consumed, &legacy),
              OUTBOX_DECODE_INVALID);
    CHECK_INT(consumed, OUTBOX_V2_SIZE);
    CHECK_INT(outbox_decode(fixture, 7, &decoded, &consumed, &legacy), OUTBOX_DECODE_NEED_MORE);

    /* Fresh store: append, capacity, durability across reopen. */
    dir = test_temp_dir();
    CHECK_INT(outbox_open(&outbox, dir, 2), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 0);
    event = make("e1", 1);
    CHECK_INT(outbox_append(&outbox, &event), ESP_OK);
    event = make("e2", 2);
    CHECK_INT(outbox_append(&outbox, &event), ESP_OK);
    event = make("e3", 3);
    CHECK_INT(outbox_append(&outbox, &event), ESP_ERR_NO_MEM);
    event.student_id = 0;
    CHECK_INT(outbox_append(&outbox, &event), ESP_ERR_INVALID_ARG);
    CHECK_INT(outbox_open(&outbox, dir, 2), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 2);

    /* A compaction interrupted after the original was renamed away. */
    char path[256], backup[256];
    snprintf(path, sizeof(path), "%s/upload_outbox.bin", dir);
    snprintf(backup, sizeof(backup), "%s/upload_outbox.bak", dir);
    CHECK_INT(rename(path, backup), 0);
    CHECK_INT(outbox_open(&outbox, dir, 2), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 2);

    /* Groups: read and removed together, in order. */
    dir = test_temp_dir();
    outbox_event_t group[20];
    CHECK_INT(outbox_open(&outbox, dir, 500), ESP_OK);
    CHECK_INT(outbox_peek(&outbox, group, 20), 0);
    for (int i = 1; i <= 23; i++) {
        char id[16];
        snprintf(id, sizeof(id), "e-%d", i);
        event = make(id, (uint16_t)i);
        CHECK_INT(outbox_append(&outbox, &event), ESP_OK);
    }
    CHECK_INT(outbox_peek(&outbox, group, 20), 20);
    CHECK_STR(group[0].event_id, "e-1");
    CHECK_STR(group[19].event_id, "e-20");
    CHECK_INT(outbox_pop(&outbox, 20, "e-19"), ESP_ERR_INVALID_STATE);
    CHECK_INT(outbox_pop(&outbox, 24, "e-23"), ESP_ERR_INVALID_STATE);
    CHECK_INT(outbox_pop(&outbox, 0, "e-1"), ESP_ERR_INVALID_ARG);
    CHECK_INT(outbox_count(&outbox), 23);
    CHECK_INT(outbox_pop(&outbox, 20, "e-20"), ESP_OK);
    CHECK_INT(outbox_count(&outbox), 3);
    CHECK_INT(outbox_peek(&outbox, group, 20), 3);
    CHECK_STR(group[0].event_id, "e-21");
}
