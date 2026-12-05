#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "drivers/button_state_machine.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"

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
    SettingsCoordinator& settings;
    AppConfig& config;
    void (*inject_button)(void* user_data, const drivers::ButtonEvent& event) = nullptr;
    void* inject_user_data = nullptr;
    void (*on_ui_changed)(void* user_data) = nullptr;
    void* ui_user_data = nullptr;
    const char* firmware_name = "pico_clock_green";
    const char* firmware_version = "0.1.0";
};

/**
 * Non-blocking MikroTik-style USB serial CLI supporting:
 * - Directory-style navigation (cd into non-leaf menus, '..', '/')
 * - Unambiguous prefix matching ('but int' -> 'buttons interactive')
 * - Unified 'get [<field>]' and 'set <field>[=]<value>' across all nodes
 * - Context-aware Tab autocompletion (commands, submenus, fields, and values)
 */
class TtyCli {
public:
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
        SettingsSounds,
        SettingsNightMode,
        System,
    };

    explicit TtyCli(TtyContext ctx);

    void print_prompt();
    void process(uint64_t now_us);
    void execute_line(const char* line, uint64_t now_us, bool persist = true);

    DirId current_dir() const { return cwd_; }

private:
    enum class CliMode : uint8_t {
        Command,
        InteractiveButtons,
        Watch,
        Import,
    };

    enum class EscState : uint8_t {
        None,
        Esc,
        Csi,
    };

    static constexpr size_t kLineCapacity = 160;
    static constexpr size_t kHistoryCapacity = 10;

    void handle_command_char(int ch, uint64_t now_us);
    void handle_tab_completion();
    void push_history(const char* line);
    void recall_history(int delta);
    void replace_line(const char* text, size_t len);
    void handle_interactive_char(int ch, uint64_t now_us);
    void handle_watch_char(int ch);
    void handle_import_line(const char* line, uint64_t now_us);

    void dispatch_dir_command(DirId dir,
                              const char* cmd,
                              int argc,
                              const char* const* argv,
                              uint64_t now_us,
                              bool persist);

    void execute_get(DirId dir, int argc, const char* const* argv);
    void execute_set(DirId dir, int argc, const char* const* argv, uint64_t now_us, bool persist);
    bool print_field_value(DirId dir, const char* field, bool include_name);
    bool set_field_value(DirId dir, const char* field, const char* val, uint64_t now_us, bool& time_changed,
                         drivers::DateTime& dt);

    void cmd_buttons(const char* cmd, int argc, const char* const* argv, uint64_t now_us);
    void cmd_alarm_trigger(uint64_t now_us);
    void cmd_sounds_action(const char* cmd, int argc, const char* const* argv, uint64_t now_us);
    void cmd_nightmode_switch(int argc, const char* const* argv);
    void cmd_system(const char* cmd);
    void cmd_export();
    void print_dir_help(DirId dir);

    void print_watch_line();
    void inject_button_sequence(drivers::Button btn, bool long_press, uint64_t now_us);
    void apply_and_save(bool persist);
    void notify_ui();
    void write_fmt(const char* fmt, ...);

    TtyContext ctx_;
    DirId cwd_ = DirId::Root;
    CliMode mode_ = CliMode::Command;
    EscState esc_state_ = EscState::None;
    char line_buf_[kLineCapacity]{};
    size_t line_len_ = 0;
    std::array<std::array<char, kLineCapacity>, kHistoryCapacity> history_{};
    size_t history_count_ = 0;
    int history_pos_ = -1;
    char saved_draft_[kLineCapacity]{};
    size_t saved_draft_len_ = 0;
    uint64_t last_watch_us_ = 0;
};

}  // namespace services
