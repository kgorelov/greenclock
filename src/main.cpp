#include <cstdio>

#include "apps/application_manager.hpp"
#include "apps/clock/clock_app.hpp"
#include "board/board.hpp"
#include "drivers/buttons.hpp"
#include "drivers/display_matrix.hpp"
#include "drivers/ds3231.hpp"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "services/clock_service.hpp"
#include "ui/canvas.hpp"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();
    display.set_brightness(128);

    drivers::Buttons buttons;
    buttons.begin();

    drivers::Ds3231 rtc;
    services::ClockService clock_service(rtc);
    clock_service.init(time_us_64());

    ui::Canvas canvas(display);
    apps::ClockApp clock_app(clock_service);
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
            std::printf("[app] ClockApp running (SET=edit, UP=date/temp, DOWN LongPress=cancel)\n");
        }
        was_usb_connected = usb_connected;

        buttons.poll(now_us);
        drivers::ButtonEvent event{};
        while (buttons.pop_event(event)) {
            app_manager.handle_event(event);
        }

        clock_service.process(now_us);
        app_manager.process(now_us);
        app_manager.render_if_needed(canvas);
        display.present_if_dirty();

        if ((now_us - last_led_toggle_us) >= kLedToggleIntervalUs) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        // Sleep until the next hardware interrupt (e.g. 1 ms display scan timer).
        __wfi();
    }

    return 0;
}
