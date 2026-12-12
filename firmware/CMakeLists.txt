cmake_minimum_required(VERSION 3.16)

# Release version; CI and test builds may override it with
# -DFIRMWARE_VERSION_OVERRIDE=<version>.
set(FIRMWARE_DEFAULT_VERSION "4.0.0-dev")
if(DEFINED FIRMWARE_VERSION_OVERRIDE)
    set(PROJECT_VER "${FIRMWARE_VERSION_OVERRIDE}")
else()
    set(PROJECT_VER "${FIRMWARE_DEFAULT_VERSION}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# The project name is also the OTA image name; keep it stable.
project(robot_attendance)
