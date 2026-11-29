#include <cstdio>

#include "apps/application_manager.hpp"
#include "apps/clock/clock_app.hpp"
#include "board/board.hpp"
#include "drivers/buttons.hpp"
#include "drivers/buzzer.hpp"
#include "drivers/display_matrix.hpp"
#include "drivers/ds3231.hpp"
#include "drivers/light_sensor.hpp"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/sound_service.hpp"
#include "ui/canvas.hpp"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();

    drivers::Buttons buttons;
    buttons.begin();

    drivers::Buzzer buzzer;
    buzzer.begin();

    drivers::LightSensor light_sensor;
    light_sensor.begin();

    drivers::Ds3231 rtc;
    services::ClockService clock_service(rtc);
    clock_service.init(time_us_64());

    services::SoundService sound_service(buzzer);
    services::AlarmService alarm_service(sound_service);
    services::BrightnessService brightness_service(light_sensor);
    services::ConfigService config_service;

    services::AppConfig saved_cfg{};
    const bool config_loaded = config_service.load(saved_cfg);
    brightness_service.set_mode(saved_cfg.brightness_mode);
    brightness_service.set_manual_level(services::brightness_percent_to_level(saved_cfg.brightness_percent));
    alarm_service.set_alarm(0, saved_cfg.alarm0);

    brightness_service.process(time_us_64());
    uint8_t applied_brightness = brightness_service.current_level();
    display.set_brightness(applied_brightness);

    ui::Canvas canvas(display);
    apps::ClockApp clock_app(clock_service, alarm_service, brightness_service, config_service);
    apps::ApplicationManager app_manager;
    app_manager.start(clock_app);

    bool led_on = false;
    bool was_usb_connected = false;
    uint64_t last_led_toggle_us = time_us_64();

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            std::printf("[config] loaded=%s mode=%s manual=%u%% alarm=%s %02u:%02u\n",
                        config_loaded ? "flash" : "defaults",
                        saved_cfg.brightness_mode == services::BrightnessMode::Auto ? "auto" : "manual",
                        saved_cfg.brightness_percent,
                        saved_cfg.alarm0.enabled ? "ON" : "OFF",
                        saved_cfg.alarm0.hour,
                        saved_cfg.alarm0.minute);
            std::printf("[app] SELECT click=time, SELECT hold=alarm, NEXT click=date/temp, NEXT hold=brightness\n");
        }
        was_usb_connected = usb_connected;

        buttons.poll(now_us);
        drivers::ButtonEvent event{};
        while (buttons.pop_event(event)) {
            if (alarm_service.is_ringing() && event.type == drivers::ButtonEventType::Press) {
                alarm_service.dismiss();
                continue;
            }
            if (saved_cfg.button_sound_enabled && event.type == drivers::ButtonEventType::Press) {
                sound_service.play_click(now_us);
            }
            app_manager.handle_event(event);
        }

        clock_service.process(now_us);

        drivers::DateTime now_dt{};
        const bool time_valid = clock_service.get_time(now_dt);
        alarm_service.process(time_valid ? &now_dt : nullptr, now_us);
        sound_service.process(now_us);

        brightness_service.process(now_us);
        const uint8_t target_brightness = brightness_service.current_level();
        if (target_brightness != applied_brightness) {
            applied_brightness = target_brightness;
            display.set_brightness(applied_brightness);
        }

        app_manager.process(now_us);
        app_manager.render_if_needed(canvas);
        display.present_if_dirty();

        if ((now_us - last_led_toggle_us) >= kLedToggleIntervalUs) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        __wfi();
    }

    return 0;
}
