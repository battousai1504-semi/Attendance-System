idf_component_register(
    SRCS
        "src/audio.c"
        "src/audio_policy.c"
        "src/dfplayer_protocol.c"
    INCLUDE_DIRS "include"
    REQUIRES storage
    PRIV_REQUIRES platform esp_driver_uart esp_timer
)
