#include <cassert>
#include <cstdio>
#include <vector>

#include "app/input_router.hpp"
#include "drivers/button_state_machine.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "fakes/memory_config_store.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"
#include "ui/application.hpp"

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

class RecordingApp final : public ui::IApplication {
public:
    void on_enter() override {}
    void on_exit() override {}
    void handle_event(const drivers::ButtonEvent& event) override { events.push_back(event); }
    void process(uint64_t) override {}
    void render(ui::Canvas&) override {}
    bool needs_render() const override { return false; }
    bool is_editing() const override { return editing; }

    bool editing = false;
    std::vector<drivers::ButtonEvent> events;
};

void drive_short_click(drivers::ButtonStateMachine& bsm,
                       app::InputRouter& router,
                       size_t btn_idx,
                       uint64_t& t) {
    std::array<bool, 3> pressed{false, false, false};
    pressed[btn_idx] = true;
    bsm.update(pressed, t);
    t += 35'000ULL;
    bsm.update(pressed, t);  // Debounced Press
    t += 80'000ULL;
    bsm.update({false, false, false}, t);
    t += 35'000ULL;
    bsm.update({false, false, false}, t);  // Debounced Release + Click

    drivers::ButtonEvent ev{};
    while (bsm.pop_event(ev)) {
        router.handle_event(ev);
    }
}

void drive_long_press(drivers::ButtonStateMachine& bsm,
                      app::InputRouter& router,
                      size_t btn_idx,
                      uint64_t& t) {
    std::array<bool, 3> pressed{false, false, false};
    pressed[btn_idx] = true;
    bsm.update(pressed, t);
    t += 35'000ULL;
    bsm.update(pressed, t);  // Debounced Press
    t += 650'000ULL;
    bsm.update(pressed, t);  // LongPress
    t += 200'000ULL;
    bsm.update(pressed, t);  // Repeat
    bsm.update({false, false, false}, t + 10'000ULL);
    t += 50'000ULL;
    bsm.update({false, false, false}, t);  // Release

    drivers::ButtonEvent ev{};
    while (bsm.pop_event(ev)) {
        router.handle_event(ev);
    }
}

void test_alarm_snooze_and_dismiss_swallowing() {
    MockPiezo piezo;
    services::SoundService sound(piezo);
    services::AlarmService alarm(sound);
    services::NightModeService night_mode;
    RecordingApp app;
    app::InputRouter router(alarm, night_mode, app);

    drivers::ButtonStateMachine bsm;
    uint64_t t = 1'000'000ULL;
    bsm.update({false, false, false}, t);
    t += 50'000ULL;

    // 1. Hardware short click on Back snoozes ringing alarm and leaks zero events.
    alarm.trigger_now(t);
    assert(alarm.is_ringing() && piezo.active);
    drive_short_click(bsm, router, 0, t);
    assert(app.events.empty());
    assert(!alarm.is_ringing() && alarm.is_snoozed() && !piezo.active);
    assert(router.active_owner(drivers::Button::Back) == app::GestureOwner::Ui);

    // 2. While snoozed (and not night-blanked), normal UI clicks pass through.
    t += 100'000ULL;
    drive_short_click(bsm, router, 1, t);
    assert(app.events.size() == 3);
    assert(app.events[2].button == drivers::Button::Next);
    assert(app.events[2].type == drivers::ButtonEventType::Click);
    app.events.clear();

    // Short Back click while snoozed also passes through and keeps alarm snoozed.
    t += 100'000ULL;
    drive_short_click(bsm, router, 0, t);
    assert(app.events.size() == 3);
    assert(app.events[2].button == drivers::Button::Back);
    assert(app.events[2].type == drivers::ButtonEventType::Click);
    assert(alarm.is_snoozed());
    app.events.clear();

    // Long press on Next while snoozed toggles enforced night mode and keeps alarm snoozed.
    t += 100'000ULL;
    drive_long_press(bsm, router, 1, t);
    assert(alarm.is_snoozed());
    assert(night_mode.override_mode() == services::NightOverride::ForceOn);
    assert(night_mode.is_screen_blanked());
    night_mode.set_override(services::NightOverride::Auto);
    night_mode.process(nullptr, t);
    app.events.clear();

    // Long press on Back/Cancel while snoozed cancels the snooze and swallows
    // LongPress/Repeat/Release.
    t += 100'000ULL;
    drive_long_press(bsm, router, 0, t);
    assert(alarm.state() == services::AlarmState::Idle);
    assert(!alarm.is_snoozed());
    assert(!piezo.active);
    assert(router.active_owner(drivers::Button::Back) == app::GestureOwner::Ui);
    assert(app.events.size() == 1);
    assert(app.events[0].type == drivers::ButtonEventType::Press);
    app.events.clear();

    // Long press on Back when alarm is Idle passes through normally.
    t += 100'000ULL;
    drive_long_press(bsm, router, 0, t);
    assert(app.events.size() >= 3);
    app.events.clear();

    // 3. Re-ring and test hardware long press on Next -> dismisses and leaks zero events.
    alarm.trigger_now(t);
    drive_long_press(bsm, router, 1, t);
    assert(app.events.empty());
    assert(alarm.state() == services::AlarmState::Idle && !piezo.active);
    assert(router.active_owner(drivers::Button::Next) == app::GestureOwner::Ui);

    // 4. CLI-injected short press (Press -> Release -> Click) & long press (Press -> LongPress -> Release).
    t += 100'000ULL;
    alarm.trigger_now(t);
    assert(router.handle_event({drivers::Button::Select, drivers::ButtonEventType::Press, t}));
    assert(router.handle_event({drivers::Button::Select, drivers::ButtonEventType::Release, t}));
    assert(router.handle_event({drivers::Button::Select, drivers::ButtonEventType::Click, t}));
    assert(app.events.empty());
    assert(alarm.is_snoozed());

    t += 100'000ULL;
    alarm.trigger_now(t);
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::Press, t}));
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::LongPress, t}));
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::Release, t}));
    assert(app.events.empty());
    assert(alarm.state() == services::AlarmState::Idle);
}

void test_night_mode_wake_swallowing_and_priority() {
    MockPiezo piezo;
    services::SoundService sound(piezo);
    services::AlarmService alarm(sound);
    services::NightModeService night_mode;
    RecordingApp app;
    app::InputRouter router(alarm, night_mode, app);

    night_mode.set_override(services::NightOverride::ForceOn);
    night_mode.process(nullptr, 1'000'000ULL);
    assert(night_mode.is_screen_blanked());

    drivers::ButtonStateMachine bsm;
    uint64_t t = 1'000'000ULL;
    bsm.update({false, false, false}, t);
    t += 50'000ULL;

    // First click wakes Night Mode and swallows entire gesture.
    drive_short_click(bsm, router, 2, t);
    assert(app.events.empty());
    assert(!night_mode.is_screen_blanked());
    assert(night_mode.is_screen_dimmed_wake());
    assert(router.active_owner(drivers::Button::Select) == app::GestureOwner::Ui);

    // Second click while already woken delivers to UI and extends wake timer.
    drive_short_click(bsm, router, 2, t);
    assert(app.events.size() == 3);
    app.events.clear();

    // Let wake timer expire -> blanked again; trigger alarm -> Alarm wakes screen & claims gesture.
    t += services::NightModeService::kWakeDurationUs + 100'000ULL;
    night_mode.process(nullptr, t);
    assert(night_mode.is_screen_blanked());

    alarm.trigger_now(t);
    drive_short_click(bsm, router, 0, t);
    assert(app.events.empty());
    assert(alarm.is_snoozed());
    assert(night_mode.is_screen_dimmed_wake());
}

void test_simultaneous_buttons_and_settings_coordinator() {
    MockPiezo piezo;
    services::SoundService sound(piezo);
    services::AlarmService alarm(sound);
    services::NightModeService night_mode;
    RecordingApp app;
    app::InputRouter router(alarm, night_mode, app);

    // Back starts a NightWake gesture; before Back finishes, Next arrives on already-woken screen -> UI!
    night_mode.set_override(services::NightOverride::ForceOn);
    night_mode.process(nullptr, 1000);
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::Press, 2000}));
    assert(!router.handle_event({drivers::Button::Next, drivers::ButtonEventType::Press, 3000}));
    assert(!router.handle_event({drivers::Button::Next, drivers::ButtonEventType::Release, 4000}));
    assert(!router.handle_event({drivers::Button::Next, drivers::ButtonEventType::Click, 4000}));
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::Release, 5000}));
    assert(router.handle_event({drivers::Button::Back, drivers::ButtonEventType::Click, 5000}));
    assert(app.events.size() == 3);

    // SettingsCoordinator syncs config and UI mute across services.
    MockLightSensor ldr;
    services::BrightnessService brightness(ldr);
    tests::MemoryConfigStore store;
    services::ConfigService config_service(store);
    domain::AppConfig cfg{};
    services::SettingsCoordinator coord(brightness, sound, alarm, night_mode, config_service, cfg);

    cfg.button_sound_enabled = true;
    cfg.brightness_mode = domain::BrightnessMode::Manual;
    cfg.brightness_percent = 70;
    cfg.alarm_volume_percent = 90;
    cfg.alarm_melody_index = 4;
    cfg.hourly_chime_enabled = true;
    night_mode.set_override(services::NightOverride::ForceOff);
    night_mode.process(nullptr, 6000);

    assert(coord.save_and_apply(true));
    assert(store.write_count() == 1);
    assert(brightness.mode() == domain::BrightnessMode::Manual);
    assert(sound.volume_percent() == 90);
    assert(sound.alarm_melody() == 4);
    assert(!sound.ui_muted());
    assert(alarm.hourly_chime_enabled());

    night_mode.set_override(services::NightOverride::ForceOn);
    night_mode.process(nullptr, 7000);
    coord.sync_ui_mute();
    assert(sound.ui_muted());
}

void test_long_press_next_toggles_forced_night_mode() {
    MockPiezo piezo;
    services::SoundService sound(piezo);
    services::AlarmService alarm(sound);
    services::NightModeService night_mode;
    RecordingApp app;
    app::InputRouter router(alarm, night_mode, app);

    drivers::ButtonStateMachine bsm;
    uint64_t t = 1'000'000ULL;
    bsm.update({false, false, false}, t);
    t += 50'000ULL;

    assert(night_mode.override_mode() == services::NightOverride::Auto);
    assert(!night_mode.is_active());

    // Short Next click passes through and does not enable forced night mode.
    drive_short_click(bsm, router, 1, t);
    assert(app.events.size() == 3);
    assert(night_mode.override_mode() == services::NightOverride::Auto);
    app.events.clear();

    // Long press on Next while editing passes through for auto-repeat.
    app.editing = true;
    t += 100'000ULL;
    drive_long_press(bsm, router, 1, t);
    assert(app.events.size() >= 3);
    assert(night_mode.override_mode() == services::NightOverride::Auto);
    app.editing = false;
    app.events.clear();

    // Long press on Next outside edit mode forces night mode on and blanks immediately.
    t += 100'000ULL;
    drive_long_press(bsm, router, 1, t);
    assert(night_mode.override_mode() == services::NightOverride::ForceOn);
    assert(night_mode.is_active());
    assert(night_mode.is_screen_blanked());
    assert(router.active_owner(drivers::Button::Next) == app::GestureOwner::Ui);
    assert(app.events.size() == 1);
    assert(app.events[0].type == drivers::ButtonEventType::Press);
    app.events.clear();

    // First click wakes the blanked screen and is swallowed.
    t += 100'000ULL;
    drive_short_click(bsm, router, 0, t);
    assert(app.events.empty());
    assert(night_mode.is_screen_dimmed_wake());

    // Another long press on Next turns enforced night mode off (returns to Auto).
    t += 100'000ULL;
    drive_long_press(bsm, router, 1, t);
    assert(night_mode.override_mode() == services::NightOverride::Auto);
    assert(router.active_owner(drivers::Button::Next) == app::GestureOwner::Ui);
    assert(app.events.size() == 1);
    assert(app.events[0].type == drivers::ButtonEventType::Press);
    night_mode.process(nullptr, t);
    assert(!night_mode.is_active());
    assert(!night_mode.is_screen_blanked());
}

}  // namespace

int main() {
    test_alarm_snooze_and_dismiss_swallowing();
    test_night_mode_wake_swallowing_and_priority();
    test_simultaneous_buttons_and_settings_coordinator();
    test_long_press_next_toggles_forced_night_mode();

    std::printf("All InputRouter and SettingsCoordinator tests passed.\n");
    return 0;
}
