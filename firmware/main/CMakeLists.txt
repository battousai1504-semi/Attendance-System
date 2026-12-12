set(CDP_COMBINED_CA_BUNDLE "${CMAKE_CURRENT_BINARY_DIR}/cdp_ca_bundle.pem")
set(CDP_GOOGLE_CA_SOURCE "${CMAKE_CURRENT_LIST_DIR}/google_tls_intermediates.pem")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CDP_GOOGLE_CA_SOURCE}")

# Google currently serves a cross-signed GTS chain whose final issuer is the
# legacy GlobalSign Root CA. Embed only the three required CA certificates:
# parsing the complete 140+ certificate Mozilla bundle exhausts heap while
# the camera and face-recognition models are active.
file(READ "${CDP_GOOGLE_CA_SOURCE}" CDP_GOOGLE_CA_CONTENT)
file(WRITE "${CDP_COMBINED_CA_BUNDLE}" "${CDP_GOOGLE_CA_CONTENT}\n")

idf_component_register(
    SRCS
        "app_main.c"
        "audio_feedback.c"
        "class_roster.c"
        "class_roster_codec.c"
        "attendance.c"
        "device_config.c"
        "device_config_codec.c"
        "dfplayer_protocol.c"
        "face_engine.cpp"
        "manual_clock.c"
        "maintenance_mode.c"
        "ota_manager.c"
        "ota_manifest.c"
        "outbox_codec.c"
        "student_db.c"
        "upload_policy.c"
        "wifi_time.c"
        "http_payload.c"
        "http_upload.c"
        "enroll_server.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES
        "${CDP_COMBINED_CA_BUNDLE}"
        "portal_enroll.html"
        "portal_config.html"
    REQUIRES
        esp32-camera
        esp_http_client
        esp_http_server
        esp_wifi
        esp_netif
        esp_event
        esp_https_ota
        app_update
        esp_psram
        mbedtls
        esp_driver_gpio
        esp_driver_uart
        spiffs
        nvs_flash
        human_face_recognition
        human_face_detect
        esp-dl
)


target_compile_definitions(${COMPONENT_LIB} PRIVATE
    CDP_FIRMWARE_VERSION=\"${PROJECT_VER}\")

# Test-only: -DCDP_TEST_DELAY_NTP_S=N delays NTP to test offline attendance.
if(CDP_TEST_DELAY_NTP_S)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        CDP_TEST_DELAY_NTP_S=${CDP_TEST_DELAY_NTP_S})
endif()

if(CDP_OTA_ROLLBACK_TEST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        CDP_OTA_ROLLBACK_TEST=1)
endif()
