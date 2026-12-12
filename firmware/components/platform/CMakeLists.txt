idf_component_register(
    SRCS
        "src/clock.c"
        "src/clock_monotonic.c"
        "src/crc32.c"
        "src/text.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer
)
