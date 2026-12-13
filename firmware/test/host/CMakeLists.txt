# Host build of every pure firmware module: cmake -S firmware/test/host -B build/host-tests
cmake_minimum_required(VERSION 3.16)
project(attendance_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(COMPONENTS ${CMAKE_CURRENT_LIST_DIR}/../../components)

add_executable(host_tests
    test_main.c
    support.c
    test_platform.c
    test_config.c
    test_settings.c
    test_faces.c
    test_setup.c
    test_roster.c
    test_outbox.c
    test_history.c
    test_attendance.c
    test_protocol.c
    test_audio.c
    test_manifest.c
    test_captive_dns.c
    ${COMPONENTS}/attendance/src/attendance.c
    ${COMPONENTS}/audio/src/audio_policy.c
    ${COMPONENTS}/audio/src/dfplayer_protocol.c
    ${COMPONENTS}/net/src/protocol.c
    ${COMPONENTS}/ota/src/manifest.c
    ${COMPONENTS}/platform/src/clock.c
    ${COMPONENTS}/platform/src/crc32.c
    ${COMPONENTS}/platform/src/text.c
    ${COMPONENTS}/storage/src/config.c
    ${COMPONENTS}/storage/src/file_util.c
    ${COMPONENTS}/storage/src/history.c
    ${COMPONENTS}/storage/src/face_db.c
    ${COMPONENTS}/storage/src/v3_import.c
    ${COMPONENTS}/portal/src/captive_dns_reply.c
    ${COMPONENTS}/setup/src/capture.c
    ${COMPONENTS}/setup/src/classroom.c
    ${COMPONENTS}/setup/src/setup_policy.c
    ${COMPONENTS}/storage/src/outbox.c
    ${COMPONENTS}/storage/src/roster.c
    ${COMPONENTS}/storage/src/settings.c
)
target_include_directories(host_tests PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/stubs
    ${COMPONENTS}/attendance/include
    ${COMPONENTS}/audio/include
    ${COMPONENTS}/net/include
    ${COMPONENTS}/ota/include
    ${COMPONENTS}/platform/include
    ${COMPONENTS}/portal/include
    ${COMPONENTS}/setup/include
    ${COMPONENTS}/storage/include
)
target_compile_definitions(host_tests PRIVATE
    _POSIX_C_SOURCE=200809L
    FIXTURE_DIR="${CMAKE_CURRENT_LIST_DIR}/fixtures"
)
target_compile_options(host_tests PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined)
target_link_options(host_tests PRIVATE -fsanitize=address,undefined)

target_link_libraries(host_tests PRIVATE m pthread)

enable_testing()
add_test(NAME host_tests COMMAND host_tests)
