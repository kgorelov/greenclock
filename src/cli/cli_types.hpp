#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "domain/app_config.hpp"
#include "drivers/button_state_machine.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"

namespace services {
class ITtyIo;
}

namespace cli {

class SoundLab;

enum class DirId : uint8_t {
    Root = 0,
    Buttons,
    Clock,
    Alarm,
    Date,
    Temperature,
    Settings,
    SettingsBrightness,
    SettingsButtonSounds,
    SettingsAlarm,
    SettingsNightMode,
    System,
    SystemSounds,
    SystemSoundsSynth,
    SystemSoundsPatch,
    SystemSoundsMidi,
};

enum class CliMode : uint8_t {
    Command = 0,
    InteractiveButtons,
    Watch,
    Import,
    MidiHexPaste,
};

class CliWriter {
public:
    explicit CliWriter(services::ITtyIo& io) : io_(io) {}

    void write(const char* text);
    void write_sv(std::string_view sv);
    void fmt(const char* format, ...);

private:
    services::ITtyIo& io_;
};

struct RuntimeStats {
    uint32_t avg_1m_millihz = 0;
    uint32_t recent_1s_millihz = 0;
    uint32_t window_seconds = 0;
    uint64_t total_ticks = 0;
    uint64_t next_sleep_us = 0;
    uint8_t brightness = 0;
    bool scan_running = false;
    bool night_blanked = false;
    bool sound_playing = false;
    bool buttons_active = false;
    bool usb_connected = false;
    bool smps_pwm = false;
};

struct CliServices {
    services::ITtyIo& io;
    services::ClockService& clock;
    services::AlarmService& alarm;
    services::BrightnessService& brightness;
    services::SoundService& sound;
    services::NightModeService& night_mode;
    services::SettingsCoordinator& settings;
    domain::AppConfig& config;
    void (*inject_button)(void* user_data, const drivers::ButtonEvent& event) = nullptr;
    void* inject_user_data = nullptr;
    void (*on_ui_changed)(void* user_data) = nullptr;
    void* ui_user_data = nullptr;
    const char* firmware_name = "pico_clock_green";
    const char* firmware_version = "0.1.0";
    SoundLab* sound_lab = nullptr;
    bool (*get_runtime_stats)(void* user_data, RuntimeStats& out) = nullptr;
    void* stats_user_data = nullptr;
    bool (*set_smps_pwm_mode)(void* user_data, bool pwm) = nullptr;
    void* smps_user_data = nullptr;
};

}  // namespace cli
