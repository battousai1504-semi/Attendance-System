#include "esp_camera.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "platform/board.h"
#include "vision/camera.h"

static const char *TAG = "camera";

esp_err_t camera_start(void)
{
    const camera_config_t config = {
        .pin_pwdn = BOARD_CAM_PWDN,
        .pin_reset = BOARD_CAM_RESET,
        .pin_xclk = BOARD_CAM_XCLK,
        .pin_sccb_sda = BOARD_CAM_SDA,
        .pin_sccb_scl = BOARD_CAM_SCL,
        .pin_d7 = BOARD_CAM_D7,
        .pin_d6 = BOARD_CAM_D6,
        .pin_d5 = BOARD_CAM_D5,
        .pin_d4 = BOARD_CAM_D4,
        .pin_d3 = BOARD_CAM_D3,
        .pin_d2 = BOARD_CAM_D2,
        .pin_d1 = BOARD_CAM_D1,
        .pin_d0 = BOARD_CAM_D0,
        .pin_vsync = BOARD_CAM_VSYNC,
        .pin_href = BOARD_CAM_HREF,
        .pin_pclk = BOARD_CAM_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size = FRAMESIZE_VGA, /* the detector needs at least 320x240 */
        .jpeg_quality = 12,
        .fb_count = 2,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_LATEST,
    };
    const esp_err_t error = esp_camera_init(&config);
    if (error == ESP_OK) ESP_LOGI(TAG, "Ready (VGA JPEG)");
    else ESP_LOGE(TAG, "Init failed: %s", esp_err_to_name(error));
    return error;
}

esp_err_t camera_restart(void)
{
    ESP_LOGW(TAG, "Restarting after repeated frame failures");
    esp_camera_deinit();
    vTaskDelay(pdMS_TO_TICKS(250));
    return camera_start();
}
