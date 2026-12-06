#include <cassert>
#include <cstdio>

#include "apps/screen_router.hpp"
#include "drivers/button_state_machine.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "fakes/in_memory_rtc.hpp"
#include "fakes/memory_config_store.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/loop_frequency_meter.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"
#include "services/temp_history_service.hpp"
#include "ui/canvas.hpp"
#include "ui/frame_buffer.hpp"

namespace {

class MockPiezo final : public drivers::IPiezoDriver {
public:
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override {
        active = (frequency_hz > 0 && duty_percent > 0);
    }
    void silence() override { active = false; }
    bool active = false;
};

class MockLightSensor final : public drivers::ILightSensor {
public:
    bool read_raw(uint16_t& value) override {
        value = 1500;
        return true;
    }
};

struct UiHarness {
    tests::InMemoryRtc rtc;
    services::ClockService clock{rtc};
    MockPiezo piezo;
    services::SoundService sound{piezo};
    services::AlarmService alarm{sound};
    MockLightSensor ldr;
    services::BrightnessService brightness{ldr};
    services::NightModeService night_mode;
    services::TempHistoryService temp_history;
    tests::MemoryConfigStore store;
    services::ConfigService config_service{store};
    domain::AppConfig config{};
    services::SettingsCoordinator settings{brightness, sound, alarm, night_mode, config_service, config};
    services::LoopFrequencyMeter loop_freq;
    ui::FrameBuffer fb;
    ui::Canvas canvas{fb};
    apps::ScreenRouter router{{
        clock,
        alarm,
        brightness,
        sound,
        night_mode,
        temp_history,
        settings,
        config,
        &loop_freq,
    }};

    void init(uint64_t now_us = 0) {
        clock.init(now_us);
        settings.apply();
        router.on_enter();
        render_if_needed();
    }

    void click(drivers::Button btn, uint64_t& t) {
        t += 100'000ULL;
        router.handle_event({btn, drivers::ButtonEventType::Press, t});
        router.handle_event({btn, drivers::ButtonEventType::Release, t + 40'000ULL});
        router.handle_event({btn, drivers::ButtonEventType::Click, t + 40'000ULL});
        t += 40'000ULL;
    }

    void long_press(drivers::Button btn, uint64_t& t) {
        t += 100'000ULL;
        router.handle_event({btn, drivers::ButtonEventType::Press, t});
        router.handle_event({btn, drivers::ButtonEventType::LongPress, t + 600'000ULL});
        router.handle_event({btn, drivers::ButtonEventType::Release, t + 650'000ULL});
        t += 650'000ULL;
    }

    bool render_if_needed() {
        if (!router.needs_render()) {
            return false;
        }
        router.render(canvas);
        return true;
    }
};

void test_navigation_home_jump_and_static_redraw_suppression() {
    UiHarness h;
    uint64_t t = 0;
    h.init(t);

    assert(h.router.active_screen() == apps::ScreenId::Clock);

    // Cycle forward through all 6 screens and wrap back to Clock.
    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::Alarm);
    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::Date);

    // Verify DateScreen renders once, then produces ZERO redundant redraws across 5 seconds.
    assert(h.render_if_needed());
    for (int i = 0; i < 100; ++i) {
        t += 50'000ULL;
        h.router.process(t);
        assert(!h.router.needs_render());
    }

    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::Temperature);
    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::TempHistory);
    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::Settings);
    h.click(drivers::Button::Next, t);
    assert(h.router.active_screen() == apps::ScreenId::Clock);

    // Back Click moves backwards; Back LongPress jumps home to Clock.
    h.click(drivers::Button::Back, t);
    assert(h.router.active_screen() == apps::ScreenId::Settings);
    h.click(drivers::Button::Back, t);
    assert(h.router.active_screen() == apps::ScreenId::TempHistory);
    h.long_press(drivers::Button::Back, t);
    assert(h.router.active_screen() == apps::ScreenId::Clock);

    // ClockScreen detects RTC second change via 20 Hz probe (colon blink on/off).
    assert(h.render_if_needed());
    h.rtc.set_time_value({2026, 11, 29, 7, 14, 0, 1});
    h.clock.process(t + 1'000'000ULL);
    h.router.process(t + 1'050'000ULL);
    assert(h.router.needs_render());
}

void test_time_and_date_editing() {
    UiHarness h;
    uint64_t t = 0;
    h.init(t);

    // 1. Edit Time: Select -> Next (+1 hr) -> Select (Minute) -> Back (-1 min) -> Select (commit)
    h.click(drivers::Button::Select, t);
    h.click(drivers::Button::Next, t);     // 14 -> 15
    h.click(drivers::Button::Select, t);   // Minute
    h.click(drivers::Button::Back, t);     // 00 -> 59
    h.click(drivers::Button::Select, t);   // Commit

    drivers::DateTime dt{};
    assert(h.clock.get_time(dt));
    assert(dt.hour == 15 && dt.minute == 59 && dt.second == 0);

    // 2. Edit Time then Cancel with Back LongPress -> unchanged
    h.click(drivers::Button::Select, t);
    h.click(drivers::Button::Next, t);
    h.long_press(drivers::Button::Back, t);
    assert(h.clock.get_time(dt));
    assert(dt.hour == 15 && dt.minute == 59);

    // 3. Edit Date: set 2024-02-29, then verify changing year to 2025 clamps day to 28!
    h.rtc.set_time_value({2024, 2, 29, 4, 15, 59, 0});
    h.clock.process(t + 2'000'000ULL);
    t += 2'000'000ULL;

    h.click(drivers::Button::Next, t);  // Alarm
    h.click(drivers::Button::Next, t);  // Date
    assert(h.router.active_screen() == apps::ScreenId::Date);

    h.click(drivers::Button::Select, t);    // Edit Year (2024)
    h.click(drivers::Button::Next, t);      // 2025 -> clamps Feb 29 to Feb 28!
    h.long_press(drivers::Button::Select, t);  // Quick-commit via Select LongPress

    assert(h.clock.get_time(dt));
    assert(dt.year == 2025 && dt.month == 2 && dt.day == 28);
    assert(dt.weekday == 5);  // 2025-02-28 is Friday (5)
}

void test_alarm_conditional_editing() {
    UiHarness h;
    uint64_t t = 0;
    h.init(t);

    h.click(drivers::Button::Next, t);  // Alarm screen
    assert(h.router.active_screen() == apps::ScreenId::Alarm);

    // Enable alarm -> 4 fields (Enabled -> Hour -> Minute -> Days)
    h.click(drivers::Button::Select, t);
    h.click(drivers::Button::Next, t);    // Enabled: false -> true
    h.click(drivers::Button::Select, t);  // Hour (default 7)
    h.click(drivers::Button::Next, t);    // 8
    h.click(drivers::Button::Select, t);  // Minute (default 0)
    h.click(drivers::Button::Next, t);    // 1
    h.click(drivers::Button::Select, t);  // Days (All -> Weekdays)
    h.click(drivers::Button::Next, t);    // Weekdays
    h.click(drivers::Button::Select, t);  // Commit!

    assert(h.config.alarm0.enabled);
    assert(h.config.alarm0.hour == 8 && h.config.alarm0.minute == 1);
    assert(h.config.alarm0.weekday_mask == domain::weekday_mask::kWeekdays);
    assert(h.store.write_count() == 1);

    // Disable alarm -> commits immediately in 1 step on Select Click!
    h.click(drivers::Button::Select, t);
    h.click(drivers::Button::Next, t);    // Enabled: true -> false
    h.click(drivers::Button::Select, t);  // Commits immediately!
    assert(!h.config.alarm0.enabled);
    assert(h.store.write_count() == 2);
}

void test_settings_preview_cancel_and_night_mode_fields() {
    UiHarness h;
    uint64_t t = 0;
    h.init(t);

    // Navigate to Settings (Back once from Clock)
    h.click(drivers::Button::Back, t);
    assert(h.router.active_screen() == apps::ScreenId::Settings);

    // Enter SettingsList (starts at item 0: ButtonSounds)
    h.click(drivers::Button::Select, t);

    // Move to Brightness (index 2): Next twice
    h.click(drivers::Button::Next, t);  // HourlyBell
    h.click(drivers::Button::Next, t);  // Brightness
    h.click(drivers::Button::Select, t);  // Edit Brightness (starts Auto)
    h.click(drivers::Button::Next, t);    // Live preview: Manual 10%
    assert(h.brightness.mode() == domain::BrightnessMode::Manual);

    // Cancel with Back LongPress -> BrightnessService reverts to Auto!
    h.long_press(drivers::Button::Back, t);
    assert(h.brightness.mode() == domain::BrightnessMode::Auto);
    assert(h.config.brightness_mode == domain::BrightnessMode::Auto);

    // Move to AlarmSound (index 6): Next 4 times from Brightness (2 -> 3 -> 4 -> 5 -> 6)
    h.click(drivers::Button::Next, t);  // NightMode
    h.click(drivers::Button::Next, t);  // TempUnit
    h.click(drivers::Button::Next, t);  // AlarmVolume
    h.click(drivers::Button::Next, t);  // AlarmSound
    h.click(drivers::Button::Select, t);  // Edit AlarmSound
    h.click(drivers::Button::Next, t);    // Live melody preview starts playing
    assert(h.piezo.active);
    h.long_press(drivers::Button::Back, t);  // Cancel stops preview & restores melody 0
    assert(!h.piezo.active);
    assert(h.sound.alarm_melody() == 0);

    // Move back to NightMode (index 3): Back 3 times (6 -> 5 -> 4 -> 3)
    h.click(drivers::Button::Back, t);
    h.click(drivers::Button::Back, t);
    h.click(drivers::Button::Back, t);
    h.click(drivers::Button::Select, t);  // Edit NightMode (currently OFF)
    h.click(drivers::Button::Next, t);    // Enable -> 5 fields!
    h.click(drivers::Button::Select, t);  // StartHour (23)
    h.click(drivers::Button::Back, t);    // 22
    h.click(drivers::Button::Select, t);  // StartMinute (0)
    h.click(drivers::Button::Next, t);    // 1
    h.click(drivers::Button::Select, t);  // EndHour (7)
    h.click(drivers::Button::Back, t);    // 6
    h.click(drivers::Button::Select, t);  // EndMinute (0)
    h.click(drivers::Button::Next, t);    // 1
    h.click(drivers::Button::Select, t);  // Commit!

    assert(h.config.night_mode.enabled);
    assert(h.config.night_mode.start_hour == 22 && h.config.night_mode.start_minute == 1);
    assert(h.config.night_mode.end_hour == 6 && h.config.night_mode.end_minute == 1);
}

void test_idle_timeouts_and_temp_screens() {
    UiHarness h;
    uint64_t t = 0;
    h.init(t);

    // 1. Temperature screen 1-click C <-> F toggle + 30s view idle timeout
    h.click(drivers::Button::Next, t);  // Alarm
    h.click(drivers::Button::Next, t);  // Date
    h.click(drivers::Button::Next, t);  // Temperature
    assert(h.router.active_screen() == apps::ScreenId::Temperature);

    h.click(drivers::Button::Select, t);
    assert(h.config.temp_unit == domain::TempUnit::Fahrenheit);

    h.router.process(t + apps::ScreenRouter::kViewIdleTimeoutUs - 1);
    assert(h.router.active_screen() == apps::ScreenId::Temperature);
    h.router.process(t + apps::ScreenRouter::kViewIdleTimeoutUs);
    assert(h.router.active_screen() == apps::ScreenId::Clock);
    t += apps::ScreenRouter::kViewIdleTimeoutUs;

    // 2. Edit mode 15s idle timeout cancels edit & returns to Clock
    h.click(drivers::Button::Back, t);    // Settings
    h.click(drivers::Button::Select, t);  // SettingsList
    h.click(drivers::Button::Select, t);  // Edit ButtonSounds
    h.click(drivers::Button::Next, t);    // Draft button_sound_enabled = true
    assert(!h.config.button_sound_enabled);

    h.router.process(t + apps::ScreenRouter::kEditIdleTimeoutUs);
    assert(h.router.active_screen() == apps::ScreenId::Clock);
    assert(!h.config.button_sound_enabled);

    // 3. Read-only Settings item showing 1-minute average loop Hz (F:1.0)
    t += apps::ScreenRouter::kEditIdleTimeoutUs;
    h.loop_freq.record_tick(0);
    h.loop_freq.record_tick(1'000'000ULL);
    h.loop_freq.record_tick(2'000'000ULL);
    h.click(drivers::Button::Back, t);    // Settings title
    h.click(drivers::Button::Select, t);  // List item 0 (ButtonSounds)
    h.click(drivers::Button::Back, t);    // Wraps to last item: LoopFreq (F:1.0)
    assert(h.router.needs_render());
    h.router.render(h.canvas);
    bool any_lit = false;
    for (uint32_t row : h.fb.rows()) {
        if (row != 0) {
            any_lit = true;
        }
    }
    assert(any_lit);
    // Clicking Select on the read-only LoopFreq item keeps showing the readout; Next wraps back to item 0
    const auto freq_rows = h.fb.rows();
    h.click(drivers::Button::Select, t);
    h.router.render(h.canvas);
    assert(h.fb.rows() == freq_rows);
    h.click(drivers::Button::Next, t);
    h.router.render(h.canvas);
    assert(h.fb.rows() != freq_rows);
}

}  // namespace

int main() {
    test_navigation_home_jump_and_static_redraw_suppression();
    test_time_and_date_editing();
    test_alarm_conditional_editing();
    test_settings_preview_cancel_and_night_mode_fields();
    test_idle_timeouts_and_temp_screens();

    std::printf("All UI screens and ScreenRouter tests passed.\n");
    return 0;
}
