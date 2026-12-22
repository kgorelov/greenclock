cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")
set(PICO_PLATFORM rp2040 CACHE STRING "Target platform")

include(cmake/pico_sdk_import.cmake)
include(cmake/git_version.cmake)

project(pico_clock_green
    VERSION ${GREENCLOCK_VERSION_NUMERIC}
    DESCRIPTION "Waveshare Pico-Clock-Green firmware"
    LANGUAGES C CXX ASM
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

pico_sdk_init()

add_executable(pico_clock_green
    src/main.cpp
    src/app/input_router.cpp
    src/app/system_runtime.cpp
    src/domain/string_utils.cpp
    src/domain/time_types.cpp
    src/board/board.cpp
    src/drivers/display_matrix.cpp
    src/drivers/button_state_machine.cpp
    src/drivers/buttons.cpp
    src/drivers/pwm_piezo_driver.cpp
    src/drivers/light_sensor.cpp
    src/drivers/ds3231_codec.cpp
    src/drivers/ds3231.cpp
    src/drivers/flash_config_store.cpp
    src/services/clock_service.cpp
    src/services/sound/midi_player.cpp
    src/services/sound/modulation.cpp
    src/services/sound/smf_reader.cpp
    src/services/sound/sound_diagnostics.cpp
    src/services/sound/sound_engine.cpp
    src/services/sound/sound_patterns.cpp
    src/services/sound/sound_service.cpp
    src/services/sound/synth_patch.cpp
    src/services/sound/voice_pool.cpp
    src/services/alarm_service.cpp
    src/services/brightness_service.cpp
    src/services/loop_frequency_meter.cpp
    src/services/night_mode_service.cpp
    src/services/temp_history_service.cpp
    src/services/config_codec.cpp
    src/services/config_service.cpp
    src/services/settings_coordinator.cpp
    src/services/tty_cli.cpp
    src/cli/line_editor.cpp
    src/cli/cli_parser.cpp
    src/cli/cli_schema.cpp
    src/cli/cli_completer.cpp
    src/cli/cli_modes.cpp
    src/cli/sound_lab.cpp
    src/ui/font.cpp
    src/ui/canvas.cpp
    src/ui/field_editor.cpp
    src/apps/screen_router.cpp
    src/apps/screens/clock_screen.cpp
    src/apps/screens/alarm_screen.cpp
    src/apps/screens/date_screen.cpp
    src/apps/screens/temp_screen.cpp
    src/apps/screens/temp_history_screen.cpp
    src/apps/screens/settings_screen.cpp
)

target_include_directories(pico_clock_green PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/config
    ${CMAKE_CURRENT_LIST_DIR}/src
)

target_compile_definitions(pico_clock_green PRIVATE
    FIRMWARE_NAME="pico_clock_green"
    FIRMWARE_VERSION="${GREENCLOCK_VERSION}"
)

target_compile_options(pico_clock_green PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(pico_clock_green
    pico_stdlib
    hardware_clocks
    hardware_spi
    hardware_pwm
    hardware_i2c
    hardware_adc
    hardware_flash
    hardware_watchdog
    pico_flash
)

pico_enable_stdio_usb(pico_clock_green 1)
pico_enable_stdio_uart(pico_clock_green 0)

pico_add_extra_outputs(pico_clock_green)
