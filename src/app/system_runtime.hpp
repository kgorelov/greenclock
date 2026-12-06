#pragma once

#include <cstdint>

#include "app/input_router.hpp"
#include "apps/screen_router.hpp"
#include "board/board.hpp"
#include "domain/app_config.hpp"
#include "drivers/buttons.hpp"
#include "drivers/display_matrix.hpp"
#include "drivers/interfaces/i_config_store.hpp"
#include "drivers/interfaces/i_rtc.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/loop_frequency_meter.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"
#include "services/temp_history_service.hpp"
#include "services/tty_cli.hpp"
#include "ui/canvas.hpp"

namespace app {

/**
 * Owns all firmware services, applications, input routing, and the cooperative
 * single-core tick sequence invoked by main().
 */
class SystemRuntime {
public:
    SystemRuntime(board::Board& board,
                  drivers::DisplayMatrix& display,
                  drivers::Buttons& buttons,
                  drivers::PwmPiezoDriver& piezo,
                  drivers::LightSensor& light_sensor,
                  drivers::IRtc& rtc,
                  drivers::IConfigStore& config_store,
                  services::ITtyIo& tty_io,
                  const char* firmware_name,
                  const char* firmware_version);

    void init(uint64_t now_us);
    void tick(uint64_t now_us);
    uint64_t next_wakeup_interval_us() const;

private:
    static void on_inject_button(void* user_data, const drivers::ButtonEvent& event);
    static void on_ui_changed(void* user_data);
    static bool on_get_stats(void* user_data, cli::RuntimeStats& out);
    static bool on_set_smps_mode(void* user_data, bool pwm);

    void poll_usb_cli(uint64_t now_us);
    void poll_buttons(uint64_t now_us);
    void update_services(uint64_t now_us);
    void update_display_brightness(uint64_t now_us);
    void update_ui_and_led(uint64_t now_us);

    board::Board& board_;
    drivers::DisplayMatrix& display_;
    drivers::Buttons& buttons_;
    drivers::PwmPiezoDriver& piezo_;
    drivers::LightSensor& light_sensor_;

    services::ClockService clock_service_;
    services::SoundService sound_service_;
    services::AlarmService alarm_service_;
    services::BrightnessService brightness_service_;
    services::NightModeService night_mode_service_;
    services::TempHistoryService temp_history_service_;
    services::ConfigService config_service_;
    domain::AppConfig app_config_{};
    services::SettingsCoordinator settings_coordinator_;
    services::LoopFrequencyMeter loop_freq_;

    ui::Canvas canvas_;
    apps::ScreenRouter screen_router_;
    InputRouter input_router_;
    services::TtyCli tty_cli_;

    uint8_t applied_brightness_ = 0;
    bool led_on_ = false;
    bool was_usb_connected_ = false;
    uint64_t last_led_toggle_us_ = 0;
};

}  // namespace app
