idf_component_register(
    SRCS "app_main.c"
    PRIV_REQUIRES attendance audio net ota platform storage vision
                  app_update esp_app_format esp_event esp_netif esp_partition esp_psram
                  nvs_flash spiffs
)
