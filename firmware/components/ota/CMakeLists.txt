idf_component_register(
    SRCS
        "src/manifest.c"
        "src/ota.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES net platform app_update esp_app_format esp_http_client esp_https_ota
                  esp_partition mbedtls
)
