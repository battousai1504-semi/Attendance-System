#include "attendance/attendance.h"
#include "harness.h"

#define NOON 1795669200 /* 2026-11-26 12:00:00 Vietnam */

static struct {
    outbox_event_t events[8];
    int count;
    esp_err_t result;
} s_cloud;

static esp_err_t fake_stage(void *context, const outbox_event_t *event)
{
    (void)context;
    if (s_cloud.result == ESP_OK) s_cloud.events[s_cloud.count++] = *event;
    return s_cloud.result;
}

static identity_t student(uint16_t id, const char *name)
{
    identity_t identity = {.face_id = 9, .student_id = id};
    snprintf(identity.name, sizeof(identity.name), "%s", name);
    snprintf(identity.class_name, sizeof(identity.class_name), "5A1");
    return identity;
}

static void at(long long monotonic, time_t wall)
{
    test_set_monotonic(monotonic);
    test_set_wall(wall);
}

void test_attendance(void)
{
    static attendance_t attendance;
    const char *dir = test_temp_dir();
    history_t history;
    CHECK_INT(history_open(&history, dir, 4096), ESP_OK);
    const attendance_config_t config = {.history = &history, .device_id = "robot-01",
                                        .stage = fake_stage};
    memset(&s_cloud, 0, sizeof(s_cloud));
    CHECK_INT(attendance_init(&attendance, &config), ESP_OK);

    /* A normal event: STT (not the face id) goes to cloud and history. */
    const identity_t an = student(7, "Lý Văn Tèo");
    at(100, NOON);
    CHECK_INT(attendance_record(&attendance, &an, 812), ATTENDANCE_RECORDED);
    CHECK_INT(s_cloud.count, 1);
    CHECK_INT(s_cloud.events[0].student_id, 7);
    CHECK_STR(s_cloud.events[0].device_id, "robot-01");
    CHECK_STR(s_cloud.events[0].timestamp, "2026-11-26 12:00:00");
    CHECK_STR(s_cloud.events[0].event_id, "1795669200-7-00000010");
    CHECK_INT(s_cloud.events[0].confidence_milli, 812);
    CHECK_INT(history_count(&history), 1);

    /* Cooldown: duplicate at 59 s, new event at 60 s. Other students free. */
    at(159, NOON + 59);
    CHECK_INT(attendance_record(&attendance, &an, 800), ATTENDANCE_DUPLICATE);
    const identity_t binh = student(8, "Vũ Đình Mẫu");
    CHECK_INT(attendance_record(&attendance, &binh, 1200), ATTENDANCE_RECORDED);
    CHECK_INT(s_cloud.events[1].confidence_milli, 1000); /* clamped */
    at(160, NOON + 60);
    CHECK_INT(attendance_record(&attendance, &an, 800), ATTENDANCE_RECORDED);

    /* A clock correction must not re-open the cooldown. */
    at(170, NOON + 60 + 3600);
    CHECK_INT(attendance_record(&attendance, &an, 800), ATTENDANCE_DUPLICATE);

    /* Reboot: the cooldown comes back from the history file. */
    CHECK_INT(attendance_init(&attendance, &config), ESP_OK);
    at(5, NOON + 90);
    CHECK_INT(attendance_record(&attendance, &an, 800), ATTENDANCE_DUPLICATE);
    at(5, NOON + 120);
    CHECK_INT(attendance_record(&attendance, &an, 800), ATTENDANCE_RECORDED);

    /* Power cut: the clock is unset. Two students are held, then dated with
     * the time they actually arrived. */
    memset(&s_cloud, 0, sizeof(s_cloud));
    CHECK_INT(attendance_init(&attendance, &config), ESP_OK);
    const identity_t chi = student(9, "Nguyễn Thị Ánh");
    at(40, 0);
    CHECK_INT(attendance_record(&attendance, &chi, 700), ATTENDANCE_HELD);
    at(70, 0);
    CHECK_INT(attendance_record(&attendance, &chi, 700), ATTENDANCE_DUPLICATE);
    CHECK_INT(attendance_record(&attendance, &binh, 700), ATTENDANCE_HELD);
    CHECK_INT(s_cloud.count, 0);
    CHECK_INT(attendance_flush_held(&attendance), 0); /* still no clock */
    at(190, NOON + 7200);                           /* NTP arrives 150 s later */
    CHECK_INT(attendance_flush_held(&attendance), 2);
    CHECK_INT(s_cloud.count, 2);
    CHECK_STR(s_cloud.events[0].timestamp, "2026-11-26 13:57:30");
    CHECK_STR(s_cloud.events[1].timestamp, "2026-11-26 13:58:00");
    CHECK_INT(attendance.held_count, 0);
    CHECK_INT(attendance_record(&attendance, &binh, 700), ATTENDANCE_RECORDED);

    /* Cloud queue failure: nothing recorded, no greeting. */
    s_cloud.result = ESP_ERR_NO_MEM;
    const identity_t dung = student(10, "Trần Dũng");
    const size_t before = history_count(&history);
    CHECK_INT(attendance_record(&attendance, &dung, 700), ATTENDANCE_FAILED);
    CHECK_INT(history_count(&history), before);
    s_cloud.result = ESP_OK;
    CHECK_INT(attendance_record(&attendance, &dung, 700), ATTENDANCE_RECORDED);

    /* History failure is tolerated once the event is in the upload queue. */
    history_t broken = history;
    snprintf(broken.path, sizeof(broken.path), "/nonexistent/attendance.csv");
    attendance.history = &broken;
    const identity_t em = student(11, "Phạm Em");
    CHECK_INT(attendance_record(&attendance, &em, 700), ATTENDANCE_RECORDED);
    attendance.stage = NULL; /* no cloud: history is the only copy */
    const identity_t giang = student(12, "Giang");
    CHECK_INT(attendance_record(&attendance, &giang, 700), ATTENDANCE_FAILED);

    CHECK_INT(attendance_record(&attendance, &(identity_t){.student_id = 0}, 1),
              ATTENDANCE_FAILED);
}
