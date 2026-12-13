idf_component_register(
    SRCS "src/attendance.c"
    INCLUDE_DIRS "include"
    REQUIRES storage
    PRIV_REQUIRES platform
)
