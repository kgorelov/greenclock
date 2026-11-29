#pragma once

#include <cstddef>
#include <cstdint>

#include "drivers/button_state_machine.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound_service.hpp"

namespace services {

class ITtyIo {
public:
    /** Returns next character (0..255) or -1 if no input is available. */
    virtual int read_char() = 0;
    virtual void write_str(const char* text) = 0;
    virtual void reboot() = 0;
    virtual ~ITtyIo() = default;
};

struct TtyContext {
    ITtyIo& io;
    ClockService& clock;
    AlarmService& alarm;
    BrightnessService& brightness;
    SoundService& sound;
    NightModeService& night_mode;
    ConfigService& config_service;
    AppConfig& config;
    void (*inject_button)(void* user_data, const drivers::ButtonEvent& event) = nullptr;
    void* inject_user_data = nullptr;
    void (*on_ui_changed)(void* user_data) = nullptr;
    void* ui_user_data = nullptr;
    const char* firmware_name = "pico_clock_green";
    const char* firmware_version = "0.1.0";
};

/**
 * Non-blocking MikroTik-style USB serial CLI supporting hierarchical commands,
 * interactive button simulation, live sensor watch mode, and export/import.
 */
class TtyCli {
public:
    explicit TtyCli(TtyContext ctx);

    void print_prompt();
    void process(uint64_t now_us);
    void execute_line(const char* line, uint64_t now_us, bool persist = true);

private:
    enum class CliMode : uint8_t {
        Command,
        InteractiveButtons,
        Watch,
        Import,
    };

    void handle_command_char(int ch, uint64_t now_us);
    void handle_interactive_char(int ch, uint64_t now_us);
    void handle_watch_char(int ch);
    void handle_import_line(const char* line, uint64_t now_us);

    void cmd_buttons(int argc, const char* const* argv, uint64_t now_us);
    void cmd_clock(int argc, const char* const* argv);
    void cmd_alarm(int argc, const char* const* argv, uint64_t now_us, bool persist);
    void cmd_date(int argc, const char* const* argv);
    void cmd_temperature(int argc, const char* const* argv, bool persist);
    void cmd_settings(int argc, const char* const* argv, uint64_t now_us, bool persist);
    void cmd_settings_sounds(int argc, const char* const* argv, uint64_t now_us, bool persist);
    void cmd_settings_nightmode(int argc, const char* const* argv, bool persist);
    void cmd_system(int argc, const char* const* argv);
    void cmd_export();

    void print_watch_line();
    void inject_button_sequence(drivers::Button btn, bool long_press, uint64_t now_us);
    void apply_and_save(bool persist);
    void notify_ui();
    void write_fmt(const char* fmt, ...);

    TtyContext ctx_;
    CliMode mode_ = CliMode::Command;
    char line_buf_[160]{};
    size_t line_len_ = 0;
    uint64_t last_watch_us_ = 0;
};

}  // namespace services
