#include "driver/gpio.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "platform/board.h"
#include "platform/device.h"

static bool s_led_on;

uint32_t device_random32(void)
{
    return esp_random();
}

void led_init(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << BOARD_STATUS_LED,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&config);
    led_set(false);
}

void led_set(bool on)
{
    s_led_on = on;
    gpio_set_level(BOARD_STATUS_LED, on ? 1 : 0);
}

void led_blink(int times, int period_ms)
{
    const bool before = s_led_on;
    for (int i = 0; i < times; i++) {
        gpio_set_level(BOARD_STATUS_LED, 1);
        vTaskDelay(pdMS_TO_TICKS(period_ms));
        gpio_set_level(BOARD_STATUS_LED, 0);
        vTaskDelay(pdMS_TO_TICKS(period_ms));
    }
    gpio_set_level(BOARD_STATUS_LED, before ? 1 : 0);
}
