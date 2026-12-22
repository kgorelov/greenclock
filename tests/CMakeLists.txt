cmake_minimum_required(VERSION 3.13)

project(greenclock_host_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Enable ASan and UBSan for host unit tests" ON)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/..")
include("${ROOT_DIR}/cmake/git_version.cmake")

add_library(greenclock_host_core STATIC
    "${ROOT_DIR}/src/app/input_router.cpp"
    "${ROOT_DIR}/src/domain/string_utils.cpp"
    "${ROOT_DIR}/src/domain/time_types.cpp"
    "${ROOT_DIR}/src/drivers/button_state_machine.cpp"
    "${ROOT_DIR}/src/drivers/ds3231_codec.cpp"
    "${ROOT_DIR}/src/services/alarm_service.cpp"
    "${ROOT_DIR}/src/services/brightness_service.cpp"
    "${ROOT_DIR}/src/services/clock_service.cpp"
    "${ROOT_DIR}/src/services/config_codec.cpp"
    "${ROOT_DIR}/src/services/config_service.cpp"
    "${ROOT_DIR}/src/services/loop_frequency_meter.cpp"
    "${ROOT_DIR}/src/services/night_mode_service.cpp"
    "${ROOT_DIR}/src/services/settings_coordinator.cpp"
    "${ROOT_DIR}/src/services/temp_history_service.cpp"
    "${ROOT_DIR}/src/services/tty_cli.cpp"
    "${ROOT_DIR}/src/cli/line_editor.cpp"
    "${ROOT_DIR}/src/cli/cli_parser.cpp"
    "${ROOT_DIR}/src/cli/cli_schema.cpp"
    "${ROOT_DIR}/src/cli/cli_completer.cpp"
    "${ROOT_DIR}/src/cli/cli_modes.cpp"
    "${ROOT_DIR}/src/cli/sound_lab.cpp"
    "${ROOT_DIR}/src/services/sound/midi_player.cpp"
    "${ROOT_DIR}/src/services/sound/modulation.cpp"
    "${ROOT_DIR}/src/services/sound/smf_reader.cpp"
    "${ROOT_DIR}/src/services/sound/sound_diagnostics.cpp"
    "${ROOT_DIR}/src/services/sound/sound_engine.cpp"
    "${ROOT_DIR}/src/services/sound/sound_patterns.cpp"
    "${ROOT_DIR}/src/services/sound/sound_service.cpp"
    "${ROOT_DIR}/src/services/sound/synth_patch.cpp"
    "${ROOT_DIR}/src/services/sound/voice_pool.cpp"
    "${ROOT_DIR}/src/ui/canvas.cpp"
    "${ROOT_DIR}/src/ui/field_editor.cpp"
    "${ROOT_DIR}/src/ui/font.cpp"
    "${ROOT_DIR}/src/apps/screen_router.cpp"
    "${ROOT_DIR}/src/apps/screens/clock_screen.cpp"
    "${ROOT_DIR}/src/apps/screens/alarm_screen.cpp"
    "${ROOT_DIR}/src/apps/screens/date_screen.cpp"
    "${ROOT_DIR}/src/apps/screens/temp_screen.cpp"
    "${ROOT_DIR}/src/apps/screens/temp_history_screen.cpp"
    "${ROOT_DIR}/src/apps/screens/settings_screen.cpp"
)

target_compile_definitions(greenclock_host_core PUBLIC
    FIRMWARE_NAME="pico_clock_green"
    FIRMWARE_VERSION="${GREENCLOCK_VERSION}"
)

target_include_directories(greenclock_host_core PUBLIC
    "${ROOT_DIR}/config"
    "${ROOT_DIR}/src"
)

set(HOST_COMPILE_OPTIONS -Wall -Wextra -Wpedantic)
set(HOST_LINK_OPTIONS)
if(ENABLE_SANITIZERS)
    list(APPEND HOST_COMPILE_OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    list(APPEND HOST_LINK_OPTIONS -fsanitize=address,undefined)
endif()

target_compile_options(greenclock_host_core PRIVATE ${HOST_COMPILE_OPTIONS})
target_link_options(greenclock_host_core PUBLIC ${HOST_LINK_OPTIONS})

enable_testing()

function(add_host_test name source)
    add_executable(${name} "${CMAKE_CURRENT_LIST_DIR}/${source}")
    target_include_directories(${name} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}"
        "${ROOT_DIR}/config"
        "${ROOT_DIR}/src"
    )
    target_compile_options(${name} PRIVATE ${HOST_COMPILE_OPTIONS})
    target_link_libraries(${name} PRIVATE greenclock_host_core)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_host_test(test_domain_utils test_domain_utils.cpp)
add_host_test(test_datetime test_datetime.cpp)
add_host_test(test_button_state_machine test_button_state_machine.cpp)
add_host_test(test_input_router test_input_router.cpp)
add_host_test(test_ui_screens test_ui_screens.cpp)
add_host_test(test_alarm_matching test_alarm_matching.cpp)
add_host_test(test_brightness_and_config test_brightness_and_config.cpp)
add_host_test(test_night_mode_and_history test_night_mode_and_history.cpp)
add_host_test(test_pwm_piezo_driver test_pwm_piezo_driver.cpp)
add_host_test(test_sound_engine test_sound_engine.cpp)
add_host_test(test_smf_reader test_smf_reader.cpp)
add_host_test(test_tty_cli test_tty_cli.cpp)
add_host_test(test_line_editor test_line_editor.cpp)
add_host_test(test_cli_completer test_cli_completer.cpp)
