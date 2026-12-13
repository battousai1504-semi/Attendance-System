idf_component_register(
    SRCS
        "src/camera.c"
        "src/face_engine.cpp"
    INCLUDE_DIRS "include"
    REQUIRES storage
    PRIV_REQUIRES platform esp32-camera human_face_detect human_face_recognition esp-dl
)
