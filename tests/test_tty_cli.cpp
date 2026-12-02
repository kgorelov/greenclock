#include <cassert>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "drivers/button_state_machine.hpp"
#include "drivers/ds3231.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound/sound_service.hpp"
#include "services/tty_cli.hpp"

namespace drivers {
static DateTime g_mock_rtc{2026, 11, 29, 7, 14, 0, 0};

bool Ds3231::begin() { return true; }
bool Ds3231::read(DateTime& out) {
    out = g_mock_rtc;
    return true;
}
bool Ds3231::set(const DateTime& value) {
    g_mock_rtc = value;
    return true;
}
bool Ds3231::read_temperature_c(float& out) {
    out = 23.5f;
    return true;
}
}  // namespace drivers

namespace services {
bool ConfigService::load(AppConfig& out) {
    out = AppConfig{};
    return false;
}
bool ConfigService::save_if_changed(const AppConfig& cfg) {
    last_saved_ = cfg;
    has_loaded_ = true;
    return true;
}
}  // namespace services

namespace {

class MockPiezo final : public drivers::IPiezoDriver {
public:
    void set_tone(uint32_t freq_hz, uint8_t duty_pct) override {
        active = true;
        last_freq = freq_hz;
        last_duty = duty_pct;
    }
    void silence() override { active = false; }
    bool active = false;
    uint32_t last_freq = 0;
    uint8_t last_duty = 0;
};

class MockLightSensor final : public drivers::ILightSensor {
public:
    bool read_raw(uint16_t& value) override {
        value = 1500;
        return true;
    }
};

class MockTtyIo final : public services::ITtyIo {
public:
    void push_input(const std::string& s) {
        for (char c : s) {
            rx.push_back(c);
        }
    }
    int read_char() override {
        if (rx.empty()) {
            return -1;
        }
        const char c = rx.front();
        rx.pop_front();
        return static_cast<unsigned char>(c);
    }
    void write_str(const char* text) override { tx += text; }
    void reboot() override { rebooted = true; }

    std::deque<char> rx;
    std::string tx;
    bool rebooted = false;
};

struct Harness {
    MockTtyIo io;
    drivers::Ds3231 rtc;
    services::ClockService clock{rtc};
    MockPiezo piezo;
    services::SoundService sound{piezo};
    services::AlarmService alarm{sound};
    MockLightSensor ldr;
    services::BrightnessService brightness{ldr};
    services::NightModeService night_mode;
    services::ConfigService config_service;
    services::AppConfig config{};
    std::vector<drivers::ButtonEvent> injected_events;
    bool ui_dirty = false;

    static void on_inject(void* ud, const drivers::ButtonEvent& ev) {
        static_cast<Harness*>(ud)->injected_events.push_back(ev);
    }
    static void on_dirty(void* ud) {
        static_cast<Harness*>(ud)->ui_dirty = true;
    }

    services::TtyCli make_cli() {
        clock.init(0);
        return services::TtyCli({
            io,
            clock,
            alarm,
            brightness,
            sound,
            night_mode,
            config_service,
            config,
            &on_inject,
            this,
            &on_dirty,
            this,
            "pico_clock_green",
            "0.1.0",
        });
    }
};

void test_commands_and_export_import() {
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("/clock set time=18:45:10 format=12 hourly-bell=on", 100);
    assert(h.config.time_format == services::TimeFormat::Hour12);
    assert(h.config.hourly_chime_enabled);

    drivers::DateTime dt{};
    assert(h.clock.get_time(dt));
    assert(dt.hour == 18 && dt.minute == 45 && dt.second == 10);

    cli.execute_line("/alarm set enabled=on time=07:15 sound=3 days=weekdays", 200);
    assert(h.config.alarm0.enabled);
    assert(h.config.alarm0.hour == 7 && h.config.alarm0.minute == 15);
    assert(h.config.alarm_melody_index == 2);
    assert(h.config.alarm0.weekday_mask == 0x1F);

    // Unified get <field> and set <field> = <value>
    cli.execute_line("settings brightness set mode = manual level = 70", 300);
    assert(h.config.brightness_mode == services::BrightnessMode::Manual);
    assert(h.config.brightness_percent == 70);

    h.io.tx.clear();
    cli.execute_line("settings brightness get mode", 310);
    assert(h.io.tx == "mode=manual\r\n");

    cli.execute_line("settings brightness set mode = auto", 320);
    assert(h.config.brightness_mode == services::BrightnessMode::Auto);

    h.io.tx.clear();
    cli.execute_line("settings brightness get mode", 330);
    assert(h.io.tx == "mode=auto\r\n");

    cli.execute_line("/settings nightmode set enabled=on start=22:30 end=06:30", 400);
    assert(h.config.night_mode.enabled);
    assert(h.config.night_mode.start_hour == 22 && h.config.night_mode.start_minute == 30);

    cli.execute_line("/settings nightmode switch on", 450);
    assert(h.night_mode.override_mode() == services::NightOverride::ForceOn);

    // Export and re-import into a fresh harness
    h.io.tx.clear();
    cli.execute_line("/settings export", 500);
    const std::string exported = h.io.tx;
    assert(exported.find("/alarm set enabled=on time=07:15 sound=3 days=weekdays") != std::string::npos);

    Harness h2;
    auto cli2 = h2.make_cli();
    h2.io.push_input("/settings import\n" + exported + "\n");
    cli2.process(600);
    assert(h2.config.alarm0.enabled);
    assert(h2.config.alarm0.hour == 7 && h2.config.alarm0.minute == 15);
    assert(h2.config.alarm_melody_index == 2);
    assert(h2.config.brightness_mode == services::BrightnessMode::Auto);
    assert(h2.config.brightness_percent == 70);
    assert(h2.config.night_mode.enabled);
}

void test_directory_navigation_and_partial_commands() {
    Harness h;
    auto cli = h.make_cli();

    assert(cli.current_dir() == services::TtyCli::DirId::Root);

    // Non-leaf command changes directory
    cli.execute_line("settings", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::Settings);

    cli.execute_line("bri", 110);
    assert(cli.current_dir() == services::TtyCli::DirId::SettingsBrightness);

    // Execute relative command inside /settings/brightness using partial prefixes
    cli.execute_line("s m = m l = 90", 120);
    assert(h.config.brightness_mode == services::BrightnessMode::Manual);
    assert(h.config.brightness_percent == 90);

    // '..' moves up to /settings; '/' moves to root
    cli.execute_line("..", 130);
    assert(cli.current_dir() == services::TtyCli::DirId::Settings);

    cli.execute_line("/", 140);
    assert(cli.current_dir() == services::TtyCli::DirId::Root);

    // Partial command: 'but int' -> 'buttons interactive'
    h.io.push_input("but int\n2#q\nsys reb\n");
    cli.process(1000);

    assert(h.injected_events.size() == 6);
    assert(h.injected_events[1].button == drivers::Button::Next);
    assert(h.injected_events[1].type == drivers::ButtonEventType::Click);
    assert(h.injected_events[4].button == drivers::Button::Select);
    assert(h.injected_events[4].type == drivers::ButtonEventType::LongPress);
    assert(h.io.rebooted);
}

void test_tab_autocompletion() {
    Harness h;
    auto cli = h.make_cli();

    // 1. Empty line Tab at root shows directory contents
    h.io.tx.clear();
    h.io.push_input("\t");
    cli.process(100);
    assert(h.io.tx.find("buttons") != std::string::npos);
    assert(h.io.tx.find("settings") != std::string::npos);

    // 2. Navigate to /settings/brightness and use Tab completion on command, field, and value:
    // "se\t" -> "settings ", "bri\t" -> "brightness ", "s\t" -> "set ", "mo\t" -> "mode ", "= \t" -> lists auto/manual, "a\t\n" -> "auto " and executes!
    h.config.brightness_mode = services::BrightnessMode::Manual;
    h.io.tx.clear();
    h.io.push_input("se\tbri\ts\tmo\t= \ta\t\n");
    cli.process(200);

    // Verify that 'auto' and 'manual' value suggestions were printed on '= \t'
    assert(h.io.tx.find("auto") != std::string::npos);
    assert(h.io.tx.find("manual") != std::string::npos);
    // And the completed command actually set mode to Auto!
    assert(h.config.brightness_mode == services::BrightnessMode::Auto);
}

void test_sounds_diagnostics() {
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("settings sounds", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::SettingsSounds);

    h.io.tx.clear();
    cli.execute_line("list", 110);
    assert(h.io.tx.find("gentle") != std::string::npos);
    assert(h.io.tx.find("urgent") != std::string::npos);
    assert(h.io.tx.find("pacman") != std::string::npos);
    assert(h.io.tx.find("tetris") != std::string::npos);
    assert(h.io.tx.find("mario") != std::string::npos);
    assert(h.io.tx.find("mortalkombat") != std::string::npos);

    cli.execute_line("set sound=mario", 120);
    assert(h.config.alarm_melody_index == 6);
    cli.execute_line("play 8", 130);
    assert(h.piezo.active && h.piezo.last_freq == 880);

    cli.execute_line("diag dc 150", 200);
    assert(h.piezo.active && h.piezo.last_duty == 100);

    cli.execute_line("stop", 250);
    assert(!h.piezo.active);

    cli.execute_line("diag tone 2400 35 100", 300);
    assert(h.piezo.active && h.piezo.last_freq == 2400 && h.piezo.last_duty == 35);

    cli.execute_line("diag sweep 2000 2600 50 100", 400);
    h.sound.process(450);
    assert(h.piezo.active);

    cli.execute_line("diag env duty", 500);
    assert(h.sound.envelope_mode() == services::EnvelopeMode::DutyRamp);

    cli.execute_line("diag suite freq", 600);
    assert(h.piezo.active && h.piezo.last_freq == 1600);
}

}  // namespace

int main() {
    test_commands_and_export_import();
    test_directory_navigation_and_partial_commands();
    test_tab_autocompletion();
    test_sounds_diagnostics();

    std::printf("All TtyCli tests passed.\n");
    return 0;
}
