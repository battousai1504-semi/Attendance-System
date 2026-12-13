idf_component_register(
    SRCS
        "src/cloud_client.c"
        "src/protocol.c"
        "src/uploader.c"
        "src/wifi_link.c"
    INCLUDE_DIRS "include"
    # Google's chain only; the full bundle does not fit beside the face models.
    EMBED_TXTFILES "certs/google_tls_intermediates.pem"
    REQUIRES storage
    PRIV_REQUIRES platform esp_event esp_http_client esp_netif esp_timer esp_wifi mbedtls
)

# Test-only: -DTEST_DELAY_NTP_S=N emulates a router whose Internet comes up late.
if(TEST_DELAY_NTP_S)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TEST_DELAY_NTP_S=${TEST_DELAY_NTP_S})
endif()
