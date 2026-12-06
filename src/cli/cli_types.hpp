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
};

}  // namespace cli
