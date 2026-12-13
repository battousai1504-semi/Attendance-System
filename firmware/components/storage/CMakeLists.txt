idf_component_register(
    SRCS
        "src/config.c"
        "src/face_db.c"
        "src/file_util.c"
        "src/history.c"
        "src/kv_nvs.c"
        "src/outbox.c"
        "src/roster.c"
        "src/settings.c"
        "src/v3_import.c"
    INCLUDE_DIRS "include"
    REQUIRES platform
    PRIV_REQUIRES nvs_flash
)
