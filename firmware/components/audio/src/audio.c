#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "audio/audio.h"
#include "audio/dfplayer_protocol.h"
#include "platform/board.h"

#define PORT               ((uart_port_t)BOARD_AUDIO_UART)
#define QUEUE_LENGTH       8
#define MODULE_BOOT_MS     1500
#define MODULE_RESET_MS    1000
#define GREETING_GUARD_MS  5000 /* let a full spoken greeting finish */
#define PROMPT_GUARD_MS    1600
#define ERROR_FILE_INDEX   5
#define ERROR_FILE_MISSING 6

typedef struct {
    uint16_t track;    /* 0 = apply settings */
    uint16_t fallback; /* played when the module reports the file missing */
    uint16_t guard_ms;
} job_t;

static const char *TAG = "audio";
static QueueHandle_t s_queue;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static audio_settings_t s_settings;
static audio_policy_t s_policy;
static bool s_responding;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void send(uint8_t command, uint16_t parameter)
{
    uint8_t frame[DFPLAYER_FRAME_SIZE];
    dfplayer_build_frame(command, parameter, true, frame);
    uart_write_bytes(PORT, frame, sizeof(frame));
    uart_wait_tx_done(PORT, pdMS_TO_TICKS(120));
}

/* Drains module responses for up to timeout_ms; returns the last DFPlayer
 * error code seen, or 0. */
static uint16_t listen(uint32_t timeout_ms)
{
    static dfplayer_stream_t stream;
    uint16_t error = 0;
    const int64_t deadline = now_ms() + timeout_ms;
    do {
        uint8_t data[32];
        const int size = uart_read_bytes(PORT, data, sizeof(data), pdMS_TO_TICKS(20));
        dfplayer_frame_t frame;
        bool more = dfplayer_stream_next(&stream, data, size > 0 ? (size_t)size : 0, &frame);
        while (more) {
            taskENTER_CRITICAL(&s_lock);
            const bool first = !s_responding;
            s_responding = true;
            taskEXIT_CRITICAL(&s_lock);
            if (first) ESP_LOGI(TAG, "DFPlayer answered on UART%d", BOARD_AUDIO_UART);
            if (frame.command == DFPLAYER_ERROR) error = frame.parameter;
            more = dfplayer_stream_next(&stream, NULL, 0, &frame);
        }
    } while (now_ms() < deadline && error == 0);
    return error;
}

static void play(uint16_t track, uint16_t guard_ms, uint16_t fallback)
{
    listen(0); /* discard answers to earlier commands */
    send(DFPLAYER_PLAY_MP3, track);
    ESP_LOGI(TAG, "Playing /mp3/%04u.mp3", (unsigned)track);
    const uint16_t error = listen(guard_ms);
    if (fallback != 0 && (error == ERROR_FILE_INDEX || error == ERROR_FILE_MISSING)) {
        ESP_LOGW(TAG, "Track %u missing on the SD card", (unsigned)track);
        play(fallback, PROMPT_GUARD_MS, 0);
    }
}

static void apply_settings(void)
{
    const audio_settings_t settings = audio_current();
    if (settings.enabled) {
        send(DFPLAYER_SET_VOLUME, settings.volume);
    } else {
        send(DFPLAYER_PAUSE, 0);
    }
}

static void audio_task(void *argument)
{
    (void)argument;
    vTaskDelay(pdMS_TO_TICKS(MODULE_BOOT_MS));
    uart_flush_input(PORT);
    send(DFPLAYER_RESET, 0);
    listen(MODULE_RESET_MS);
    send(DFPLAYER_SELECT_DEVICE, DFPLAYER_DEVICE_SD);
    listen(300);
    apply_settings();
    listen(300);
    ESP_LOGI(TAG, "Ready (%s)", audio_module_responding() ? "module answered" :
                                "no answer yet; sound may still work");
    while (true) {
        job_t job;
        if (xQueueReceive(s_queue, &job, pdMS_TO_TICKS(200)) != pdTRUE) {
            listen(0);
        } else if (job.track == 0) {
            apply_settings();
        } else if (audio_current().enabled) {
            play(job.track, job.guard_ms, job.fallback);
        }
    }
}

esp_err_t audio_start(const audio_settings_t *settings)
{
    if (s_queue != NULL) return ESP_ERR_INVALID_STATE;
    s_settings = *settings;
    audio_policy_init(&s_policy);
    const uart_config_t uart = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t error = uart_driver_install(PORT, 256, 0, 0, NULL, 0);
    if (error == ESP_OK) error = uart_param_config(PORT, &uart);
    if (error == ESP_OK) {
        error = uart_set_pin(PORT, BOARD_AUDIO_TX, BOARD_AUDIO_RX, UART_PIN_NO_CHANGE,
                             UART_PIN_NO_CHANGE);
    }
    if (error != ESP_OK) return error;
    s_queue = xQueueCreate(QUEUE_LENGTH, sizeof(job_t));
    if (s_queue == NULL) return ESP_ERR_NO_MEM;
    return xTaskCreate(audio_task, "audio", 4096, NULL, 3, NULL) == pdPASS ? ESP_OK
                                                                          : ESP_ERR_NO_MEM;
}

static void enqueue(const job_t *job)
{
    if (s_queue != NULL && xQueueSend(s_queue, job, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Queue full; track %u dropped", (unsigned)job->track);
    }
}

void audio_apply(const audio_settings_t *settings)
{
    taskENTER_CRITICAL(&s_lock);
    s_settings = *settings;
    taskEXIT_CRITICAL(&s_lock);
    const job_t job = {.track = 0};
    enqueue(&job);
}

audio_settings_t audio_current(void)
{
    taskENTER_CRITICAL(&s_lock);
    const audio_settings_t settings = s_settings;
    taskEXIT_CRITICAL(&s_lock);
    return settings;
}

void audio_play(sound_t sound)
{
    if (s_queue == NULL || !audio_current().enabled) return;
    taskENTER_CRITICAL(&s_lock);
    const bool allowed = audio_policy_allow(&s_policy, sound, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    if (!allowed) return;
    const job_t job = {.track = (uint16_t)sound, .guard_ms = PROMPT_GUARD_MS};
    enqueue(&job);
}

void audio_greet(uint16_t student_id)
{
    if (s_queue == NULL || !audio_current().enabled || student_id == 0 ||
        student_id > GREETING_STUDENT_MAX) {
        return;
    }
    taskENTER_CRITICAL(&s_lock);
    audio_policy_note_greeting(&s_policy, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    const job_t job = {.track = GREETING_TRACK_BASE + student_id,
                       .fallback = SOUND_SUCCESS, .guard_ms = GREETING_GUARD_MS};
    enqueue(&job);
}

esp_err_t audio_play_track(uint16_t track)
{
    if (!audio_is_playable_track(track)) return ESP_ERR_INVALID_ARG;
    if (s_queue == NULL || !audio_current().enabled) return ESP_ERR_INVALID_STATE;
    const bool greeting = track > GREETING_TRACK_BASE;
    const job_t job = {.track = track,
                       .fallback = greeting ? SOUND_SUCCESS : 0,
                       .guard_ms = greeting ? GREETING_GUARD_MS : PROMPT_GUARD_MS};
    return xQueueSend(s_queue, &job, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

bool audio_module_responding(void)
{
    taskENTER_CRITICAL(&s_lock);
    const bool responding = s_responding;
    taskEXIT_CRITICAL(&s_lock);
    return responding;
}
