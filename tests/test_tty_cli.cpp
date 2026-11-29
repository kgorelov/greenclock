#include <cassert>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "drivers/button_state_machine.hpp"
#include "drivers/buzzer.hpp"
#include "drivers/ds3231.hpp"
#include "drivers/light_sensor.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound_service.hpp"
#include "services/tty_cli.hpp"

// Host stubs for hardware-backed Ds3231, ConfigService, and pico/time.h
uint64_t time_us_64() {
    return 1'000'000;
}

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

class MockBuzzer final : public drivers::IBuzzer {
public:
    void start_note(uint16_t, uint8_t) override { active = true; }
    void stop() override { active = false; }
    bool active = false;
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
    MockBuzzer buzzer;
    services::SoundService sound{buzzer};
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

    cli.execute_line("/settings brightness set 70", 300);
    assert(h.config.brightness_mode == services::BrightnessMode::Manual);
    assert(h.config.brightness_percent == 70);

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
    assert(h2.config.brightness_percent == 70);
    assert(h2.config.night_mode.enabled);
}

void test_buttons_interactive_and_reboot() {
    Harness h;
    auto cli = h.make_cli();

    h.io.push_input("buttons interactive\n2#q\nsystem reboot\n");
    cli.process(1000);

    // '2' -> Click Next (Press, Click, Release); '#' -> LongPress Select (Press, LongPress, Release)
    assert(h.injected_events.size() == 6);
    assert(h.injected_events[1].button == drivers::Button::Next);
    assert(h.injected_events[1].type == drivers::ButtonEventType::Click);
    assert(h.injected_events[4].button == drivers::Button::Select);
    assert(h.injected_events[4].type == drivers::ButtonEventType::LongPress);
    assert(h.io.rebooted);
}

}  // namespace

int main() {
    test_commands_and_export_import();
    test_buttons_interactive_and_reboot();

    std::printf("All TtyCli tests passed.\n");
    return 0;
}
