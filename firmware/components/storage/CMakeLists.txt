idf_component_register(
    SRCS
        "src/config.c"
        "src/file_util.c"
        "src/history.c"
        "src/identity.c"
        "src/kv_nvs.c"
        "src/outbox.c"
        "src/roster.c"
        "src/settings.c"
    INCLUDE_DIRS "include"
    REQUIRES platform
    PRIV_REQUIRES nvs_flash
)
