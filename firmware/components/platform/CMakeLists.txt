idf_component_register(
    SRCS
        "src/clock.c"
        "src/clock_device.c"
        "src/crc32.c"
        "src/device.c"
        "src/text.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer esp_driver_gpio esp_hw_support
)
