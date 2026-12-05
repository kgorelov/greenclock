#include <cstdio>

#include "apps/application_manager.hpp"
#include "apps/clock/clock_app.hpp"
#include "board/board.hpp"
#include "drivers/buttons.hpp"
#include "drivers/display_matrix.hpp"
#include "drivers/ds3231.hpp"
#include "drivers/flash_config_store.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "pico/stdlib.h"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound/sound_service.hpp"
#include "services/temp_history_service.hpp"
#include "services/tty_cli.hpp"
#include "ui/canvas.hpp"

#ifndef FIRMWARE_NAME
#define FIRMWARE_NAME "pico_clock_green"
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "0.1.0"
#endif

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;
constexpr uint64_t kAlarmLedToggleIntervalUs = 150'000;

class PicoTtyIo final : public services::ITtyIo {
public:
    int read_char() override {
        const int ch = getchar_timeout_us(0);
        return (ch == PICO_ERROR_TIMEOUT) ? -1 : ch;
    }

    void write_str(const char* text) override {
        if (text != nullptr) {
            std::fputs(text, stdout);
            std::fflush(stdout);
        }
    }

    void reboot() override {
        watchdog_reboot(0, 0, 0);
        while (true) {
            tight_loop_contents();
        }
    }
};

void inject_button_cb(void* user_data, const drivers::ButtonEvent& event) {
    static_cast<drivers::Buttons*>(user_data)->inject_event(event);
}

void ui_changed_cb(void* user_data) {
    static_cast<apps::ClockApp*>(user_data)->mark_dirty();
}

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();

    drivers::Buttons buttons;
    buttons.begin();

    drivers::PwmPiezoDriver piezo;
    piezo.init();

    drivers::LightSensor light_sensor;
    light_sensor.begin();

    drivers::Ds3231 rtc;
    services::ClockService clock_service(rtc);
    clock_service.init(time_us_64());

    services::SoundService sound_service(piezo);
    services::AlarmService alarm_service(sound_service);
    services::BrightnessService brightness_service(light_sensor);
    services::NightModeService night_mode_service;
    services::TempHistoryService temp_history_service;
    drivers::FlashConfigStore config_store;
    services::ConfigService config_service(config_store);

    services::AppConfig app_config{};
    config_service.load(app_config);
    brightness_service.set_mode(app_config.brightness_mode);
    brightness_service.set_manual_level(services::brightness_percent_to_level(app_config.brightness_percent));
    sound_service.set_volume_percent(app_config.alarm_volume_percent);
    sound_service.set_alarm_melody(app_config.alarm_melody_index);
    alarm_service.set_hourly_chime_enabled(app_config.hourly_chime_enabled);
    alarm_service.set_alarm(0, app_config.alarm0);
    night_mode_service.set_config(app_config.night_mode);

    drivers::DateTime init_dt{};
    const bool init_valid = clock_service.get_time(init_dt);
    night_mode_service.process(init_valid ? &init_dt : nullptr, time_us_64());
    sound_service.set_ui_muted(!app_config.button_sound_enabled || night_mode_service.is_quiet_active());
    const auto init_night_state = night_mode_service.is_screen_blanked()
                                      ? services::NightBrightnessState::Blanked
                                      : (night_mode_service.is_screen_dimmed_wake()
                                             ? services::NightBrightnessState::WakeDim10
                                             : services::NightBrightnessState::Normal);
    brightness_service.process(time_us_64(), init_night_state);
    uint8_t applied_brightness = brightness_service.current_level();
    display.set_brightness(applied_brightness);

    ui::Canvas canvas(display);
    apps::ClockApp clock_app(clock_service,
                             alarm_service,
                             brightness_service,
                             sound_service,
                             night_mode_service,
                             temp_history_service,
                             config_service,
                             app_config);
    apps::ApplicationManager app_manager;
    app_manager.start(clock_app);

    PicoTtyIo tty_io;
    services::TtyContext tty_ctx{
        tty_io,
        clock_service,
        alarm_service,
        brightness_service,
        sound_service,
        night_mode_service,
        config_service,
        app_config,
        &inject_button_cb,
        &buttons,
        &ui_changed_cb,
        &clock_app,
        FIRMWARE_NAME,
        FIRMWARE_VERSION,
    };
    services::TtyCli tty_cli(tty_ctx);

    bool led_on = false;
    bool was_usb_connected = false;
    uint8_t swallowed_buttons_mask = 0;
    uint8_t swallowed_long_mask = 0;
    uint64_t last_led_toggle_us = time_us_64();

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            tty_cli.print_prompt();
        }
        was_usb_connected = usb_connected;

        if (usb_connected) {
            tty_cli.process(now_us);
        }

        sound_service.set_ui_muted(!app_config.button_sound_enabled || night_mode_service.is_quiet_active());

        buttons.poll(now_us);
        drivers::ButtonEvent event{};
        while (buttons.pop_event(event)) {
            if (alarm_service.handle_button_event(event, now_us)) {
                if (night_mode_service.is_screen_blanked()) {
                    night_mode_service.wake_on_button(now_us);
                }
                continue;
            }
            const uint8_t btn_bit = static_cast<uint8_t>(1u << static_cast<uint8_t>(event.button));
            if ((swallowed_buttons_mask & btn_bit) != 0) {
                if (event.type == drivers::ButtonEventType::LongPress) {
                    swallowed_long_mask = static_cast<uint8_t>(swallowed_long_mask | btn_bit);
                } else if (event.type == drivers::ButtonEventType::Click ||
                           (event.type == drivers::ButtonEventType::Release &&
                            (swallowed_long_mask & btn_bit) != 0)) {
                    swallowed_buttons_mask = static_cast<uint8_t>(swallowed_buttons_mask & ~btn_bit);
                    swallowed_long_mask = static_cast<uint8_t>(swallowed_long_mask & ~btn_bit);
                }
                continue;
            }
            if (event.type == drivers::ButtonEventType::Press && night_mode_service.wake_on_button(now_us)) {
                swallowed_buttons_mask = static_cast<uint8_t>(swallowed_buttons_mask | btn_bit);
                continue;
            }
            app_manager.handle_event(event);
        }

        clock_service.process(now_us);

        drivers::DateTime now_dt{};
        const bool time_valid = clock_service.get_time(now_dt);
        float temp_c = 0.0f;
        const bool temp_valid = clock_service.get_temperature_c(temp_c);

        night_mode_service.process(time_valid ? &now_dt : nullptr, now_us);
        temp_history_service.process(time_valid ? &now_dt : nullptr, temp_valid, temp_c, now_us);
        alarm_service.process(time_valid ? &now_dt : nullptr, now_us, night_mode_service.is_quiet_active());
        if (alarm_service.is_ringing() && night_mode_service.is_screen_blanked()) {
            night_mode_service.wake_on_button(now_us);
        }
        sound_service.process(now_us);

        const auto night_state = night_mode_service.is_screen_blanked()
                                     ? services::NightBrightnessState::Blanked
                                     : (night_mode_service.is_screen_dimmed_wake()
                                            ? services::NightBrightnessState::WakeDim10
                                            : services::NightBrightnessState::Normal);
        brightness_service.process(now_us, night_state);
        const uint8_t target_brightness = brightness_service.current_level();
        if (target_brightness != applied_brightness) {
            applied_brightness = target_brightness;
            display.set_brightness(applied_brightness);
        }

        app_manager.process(now_us);
        app_manager.render_if_needed(canvas);
        display.present_if_dirty();

        const uint64_t led_interval_us =
            alarm_service.is_ringing() ? kAlarmLedToggleIntervalUs : kLedToggleIntervalUs;
        if ((now_us - last_led_toggle_us) >= led_interval_us) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        __wfi();
    }

    return 0;
}
