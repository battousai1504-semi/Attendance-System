idf_component_register(
    SRCS
        "src/capture.c"
        "src/classroom.c"
        "src/setup_policy.c"
    INCLUDE_DIRS "include"
    REQUIRES audio storage pthread
)
