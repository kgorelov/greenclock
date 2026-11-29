#include <cstdio>

#include "board/board.hpp"
#include "pico/stdlib.h"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;
constexpr uint64_t kHeartbeatIntervalUs = 5'000'000;

}  // namespace

int main() {
    board::Board board;
    board.init();

    bool led_on = false;
    bool was_usb_connected = false;
    uint64_t last_led_toggle_us = time_us_64();
    uint64_t last_heartbeat_us = last_led_toggle_us;

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            last_heartbeat_us = now_us;
        }
        was_usb_connected = usb_connected;

        if ((now_us - last_led_toggle_us) >= kLedToggleIntervalUs) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        if (usb_connected && (now_us - last_heartbeat_us) >= kHeartbeatIntervalUs) {
            last_heartbeat_us = now_us;
            std::printf("[alive] uptime_s=%llu\n",
                        static_cast<unsigned long long>(now_us / 1'000'000));
        }

        tight_loop_contents();
    }

    return 0;
}
