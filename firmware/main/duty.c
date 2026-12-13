#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "audio/audio.h"
#include "duty.h"
#include "net/wifi_link.h"
#include "ota/ota.h"
#include "platform/board.h"
#include "platform/clock.h"
#include "platform/device.h"
#include "portal/portal.h"
#include "setup/capture.h"
#include "setup/setup_policy.h"
#include "storage/config.h"
#include "storage/settings.h"
#include "vision/camera.h"
#include "vision/face_engine.h"

#define MATCH_THRESHOLD      0.46f
#define CAMERA_FAILURE_LIMIT 3
#define BUTTON_HOLD_MS       2500

static const char *TAG = "duty";
static duty_config_t s_config;
EXT_RAM_BSS_ATTR static capture_t s_capture;
static setup_policy_t s_policy;
static bool s_complete;      /* cached setup_is_complete() */
static int s_camera_failures;
static float s_embedding[FACE_EMBEDDING_SIZE];

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void pause_ms(int ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/* One frame; restarts the camera after repeated failures. */
static face_look_t look(float *embedding)
{
    const face_look_t seen = face_engine_look(embedding);
    s_camera_failures = seen.faces < 0 ? s_camera_failures + 1 : 0;
    if (s_camera_failures >= CAMERA_FAILURE_LIMIT) {
        s_camera_failures = 0;
        if (camera_restart() != ESP_OK) audio_play(SOUND_ERROR);
    }
    return seen;
}

/* ---- attendance ---- */

static void check_in(const student_t *student, float similarity)
{
    const int confidence = (int)(similarity * 1000.0f);
    switch (attendance_record(s_config.attendance, student, confidence)) {
        case ATTENDANCE_RECORDED:
        case ATTENDANCE_HELD:
            audio_greet(student->id);
            ESP_LOGI(TAG, "ATTENDANCE STT %u %s (%d‰)", (unsigned)student->id, student->name,
                     confidence);
            led_blink(2, 150);
            break;
        case ATTENDANCE_DUPLICATE:
            audio_play(SOUND_DUPLICATE);
            led_blink(1, 100);
            break;
        case ATTENDANCE_HELD_FULL:
            audio_play(SOUND_NO_CLOCK);
            led_blink(3, 200);
            break;
        case ATTENDANCE_FAILED:
            audio_play(SOUND_ERROR);
            led_blink(4, 200);
            break;
    }
}

static void recognise_once(void)
{
    led_set(true);
    const face_look_t seen = look(s_embedding);
    if (seen.faces <= 0) {
        pause_ms(seen.faces == 0 ? 200 : 500);
        return;
    }
    const face_match_t match = classroom_match(s_config.room, s_embedding, MATCH_THRESHOLD, 0);
    student_t student;
    if (match.student_id != 0 && classroom_student(s_config.room, match.student_id, &student)) {
        check_in(&student, match.similarity);
    }
    pause_ms(100);
}

/* ---- setup ---- */

static capture_frame_t capture_look(void *context, float *embedding)
{
    (void)context;
    const face_look_t seen = look(embedding);
    return (capture_frame_t){.faces = seen.faces, .face_width = seen.face_width};
}

static void capture_say(void *context, sound_t sound)
{
    (void)context;
    audio_play(sound);
}

static void run_capture(void)
{
    const portal_capture_request_t request = portal_take_capture_request();
    if (request.cancel) capture_cancel(&s_capture);
    if (request.start) {
        capture_cancel(&s_capture);
        capture_start(&s_capture, request.student_id, request.force, now_ms());
    }
    if (!request.start && !capture_running(&s_capture)) return;
    capture_step(&s_capture, now_ms());
    portal_publish_capture(&s_capture.status);
}

/* BOOT held long enough; true once per press. */
static bool button_requested(void)
{
    static int64_t pressed_since;
    static bool reported;
    if (gpio_get_level(BOARD_BOOT_BUTTON) != 0) {
        pressed_since = 0;
        reported = false;
        return false;
    }
    if (pressed_since == 0) pressed_since = now_ms();
    if (reported || now_ms() - pressed_since < BUTTON_HOLD_MS) return false;
    reported = true;
    return true;
}

static void set_complete(bool complete)
{
    if (s_complete == complete) return; /* spare the flash */
    if (setup_set_complete(s_config.kv, complete) == ESP_OK) s_complete = complete;
}

/* New cloud settings start with a restart; nothing waiting is lost. */
static void restart_if_needed(void)
{
    if (!portal_restart_needed()) return;
    attendance_flush_held(s_config.attendance);
    ESP_LOGI(TAG, "Restarting with the new settings");
    esp_restart();
}

static void enter(setup_mode_t mode, setup_mode_t previous)
{
    static const char *const names[] = {"on duty", "setup", "on duty, setup page offered"};
    ESP_LOGI(TAG, "Now %s", names[mode]);
    if (mode == SETUP_CLOSED) {
        pause_ms(1500); /* the page's last answer still has to arrive */
        portal_close();
        if (previous == SETUP_SESSION) {
            set_complete(true);
            restart_if_needed();
            audio_play(SOUND_READY);
        }
        return;
    }
    if (mode == SETUP_SESSION) set_complete(false);
    if (!portal_is_open()) {
        if (portal_open() != ESP_OK) ESP_LOGE(TAG, "Setup page unavailable");
        audio_play(mode == SETUP_SESSION ? SOUND_SETUP : SOUND_OFFLINE);
    }
}

static setup_mode_t update_mode(bool requested)
{
    const bool finished = portal_take_finish();
    if (finished && !s_config.configured) {
        static config_values_t saved; /* first setup: saved during this session */
        s_config.configured = config_load(s_config.kv, &saved, NULL) == ESP_OK;
    }
    const setup_facts_t facts = {
        .now_s = clock_monotonic_s(),
        .configured = s_config.configured,
        .enrolled = classroom_counts(s_config.room).enrolled,
        .complete = s_complete,
        .requested = requested || button_requested(),
        .finished = finished,
        .capturing = capture_running(&s_capture),
        .offline_s = wifi_link_offline_s(),
        .last_used_s = portal_last_used_s(),
    };
    const setup_mode_t previous = s_policy.mode;
    const setup_mode_t mode = setup_policy_update(&s_policy, &facts);
    if (mode != previous) enter(mode, previous);
    return mode;
}

void duty_run(const duty_config_t *config)
{
    s_config = *config;
    const gpio_config_t button = {.pin_bit_mask = 1ULL << BOARD_BOOT_BUTTON,
                                  .mode = GPIO_MODE_INPUT,
                                  .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&button);
    const capture_ops_t ops = {.look = capture_look, .say = capture_say};
    capture_init(&s_capture, s_config.room, &ops);
    s_complete = setup_is_complete(s_config.kv);

    const bool requested = setup_request_pending(s_config.kv);
    if (requested) setup_request_clear(s_config.kv);
    if (update_mode(requested) == SETUP_CLOSED) audio_play(SOUND_READY);
    ESP_LOGI(TAG, "Ready after %lld ms", (long long)now_ms());

    while (true) {
        if (ota_in_progress()) {
            led_set(false);
            pause_ms(500);
            continue;
        }
        const int dated = attendance_flush_held(s_config.attendance);
        if (dated > 0) ESP_LOGI(TAG, "Dated and saved %d held events", dated);
        run_capture();
        if (update_mode(false) == SETUP_SESSION) {
            led_set((now_ms() / 500) % 2 == 0);
            pause_ms(50);
        } else {
            recognise_once();
        }
    }
}
