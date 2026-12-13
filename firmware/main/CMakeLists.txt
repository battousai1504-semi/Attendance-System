idf_component_register(
    SRCS "app_main.c" "duty.c"
    PRIV_REQUIRES attendance audio net ota platform portal setup storage vision
                  app_update esp_app_format esp_driver_gpio esp_partition esp_psram esp_timer
                  nvs_flash spiffs
)
