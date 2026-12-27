#include "harness.h"
#include "net/protocol.h"

static void check_backoff(uint32_t failures, uint32_t nominal)
{
    const uint32_t low = nominal - nominal / 4;
    uint32_t high = nominal + nominal / 4;
    if (high > CLOUD_BACKOFF_MAX_MS) high = CLOUD_BACKOFF_MAX_MS;
    const uint32_t samples[] = {0, 1, 0x7fffffffU, UINT32_MAX};
    for (size_t i = 0; i < 4; i++) {
        const uint32_t delay = cloud_backoff_ms(failures, samples[i]);
        CHECK(delay >= low && delay <= high);
    }
}

void test_protocol(void)
{
    const cloud_identity_t robot = {"robot-01", "secret", "4.0.0-dev"};
    outbox_event_t event;
    memset(&event, 0, sizeof(event));
    strcpy(event.event_id, "1795682021-1-3aa81edb");
    strcpy(event.device_id, "robot-01");
    event.student_id = 1;
    strcpy(event.name, "Nguyễn \"A\"");
    strcpy(event.class_name, "5A1");
    strcpy(event.timestamp, "2026-11-26 15:33:41");
    event.confidence_milli = 631;

    char json[CLOUD_REQUEST_MAX];
    CHECK(cloud_build_attendance(&robot, &event, json, sizeof(json)));
    CHECK_STR(json,
              "{\"api_version\":2,\"type\":\"attendance\",\"device_id\":\"robot-01\","
              "\"token\":\"secret\",\"firmware_version\":\"4.0.0-dev\","
              "\"event_id\":\"1795682021-1-3aa81edb\",\"student_id\":1,"
              "\"name\":\"Nguyễn \\\"A\\\"\",\"class\":\"5A1\","
              "\"timestamp\":\"2026-11-26 15:33:41\",\"confidence_milli\":631,"
              "\"method\":\"FACE\",\"session_id\":\"\"}");
    char small[40];
    CHECK(!cloud_build_attendance(&robot, &event, small, sizeof(small)));
    event.student_id = 0;
    CHECK(!cloud_build_attendance(&robot, &event, json, sizeof(json)));

    /* A group; what does not fit is left for the next request. */
    outbox_event_t group[2] = {event, event};
    group[0].student_id = 1;
    group[1].student_id = 2;
    strcpy(group[1].event_id, "e-2");
    CHECK_INT(cloud_build_batch(&robot, group, 2, 9, json, sizeof(json)), 2);
    CHECK_STR(json,
              "{\"api_version\":2,\"type\":\"attendance_batch\",\"device_id\":\"robot-01\","
              "\"token\":\"secret\",\"firmware_version\":\"4.0.0-dev\",\"events\":["
              "{\"method\":\"FACE\",\"event_id\":\"1795682021-1-3aa81edb\",\"student_id\":1,"
              "\"name\":\"Nguyễn \\\"A\\\"\",\"class\":\"5A1\","
              "\"timestamp\":\"2026-11-26 15:33:41\",\"confidence_milli\":631},"
              "{\"method\":\"FACE\",\"event_id\":\"e-2\",\"student_id\":2,"
              "\"name\":\"Nguyễn \\\"A\\\"\",\"class\":\"5A1\","
              "\"timestamp\":\"2026-11-26 15:33:41\",\"confidence_milli\":631}],"
              "\"pending_events\":7}");
    char tight[420];
    CHECK_INT(cloud_build_batch(&robot, group, 2, 9, tight, sizeof(tight)), 1);
    CHECK(strstr(tight, "\"confidence_milli\":631}],\"pending_events\":8}") != NULL);
    CHECK_INT(cloud_build_batch(&robot, group, 2, 9, small, sizeof(small)), 0);
    CHECK_INT(cloud_build_batch(&robot, group, 0, 0, json, sizeof(json)), 0);
    group[0].student_id = 0;
    CHECK_INT(cloud_build_batch(&robot, group, 2, 9, json, sizeof(json)), 0);

    cloud_heartbeat_t heartbeat = {.uptime_s = 60, .rssi = -61, .free_heap = 150000,
                                   .free_psram = 5000000, .pending_events = 2,
                                   .sync_latency_ms = 842, .consecutive_failures = 1,
                                   .last_error = "attendance:err:http_500"};
    CHECK(cloud_build_heartbeat(&robot, &heartbeat, json, sizeof(json)));
    CHECK(strstr(json, "\"type\":\"heartbeat\"") != NULL);
    CHECK(strstr(json, "\"uptime_seconds\":60,\"rssi\":-61,\"free_heap\":150000") != NULL);
    CHECK(strstr(json, "\"last_error\":\"attendance:err:http_500\"}") != NULL);
    heartbeat.rssi = 5;
    CHECK(!cloud_build_heartbeat(&robot, &heartbeat, json, sizeof(json)));
    CHECK(cloud_build_ota_request(&robot, json, sizeof(json)));
    CHECK(strstr(json, "\"type\":\"ota_manifest\"") != NULL);

    const char *accepted = "{\"ok\":true,\"event_id\":\"e-1\",\"duplicate\":false}";
    CHECK(cloud_response_accepts(accepted, "event_id", "e-1"));
    CHECK(!cloud_response_accepts(accepted, "event_id", "e-2"));
    CHECK(!cloud_response_accepts("{\"ok\":false,\"event_id\":\"e-1\"}", "event_id", "e-1"));
    CHECK_INT(cloud_classify_failure(true, 0, ""), CLOUD_RETRY);
    CHECK_INT(cloud_classify_failure(false, 503, ""), CLOUD_RETRY);
    CHECK_INT(cloud_classify_failure(false, 200, "{\"retryable\":true}"), CLOUD_RETRY);
    CHECK_INT(cloud_classify_failure(false, 400, "{\"retryable\":false}"), CLOUD_DEFER);

    CHECK_INT(cloud_backoff_ms(0, 123), 0);
    check_backoff(1, 5000);
    check_backoff(2, 10000);
    check_backoff(3, 20000);
    check_backoff(6, 160000);
    check_backoff(7, 300000);
    check_backoff(1000, 300000);
}
