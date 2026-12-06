#include <cstdio>

#include "app/system_runtime.hpp"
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
#include "pico/time.h"
#include "services/tty_cli.hpp"

#ifndef FIRMWARE_NAME
#define FIRMWARE_NAME "pico_clock_green"
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "0.1.0"
#endif

namespace {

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

volatile bool g_usb_rx_wakeup = false;

void on_usb_chars_available(void*) {
    g_usb_rx_wakeup = true;
}

bool consume_usb_rx_pending() {
    const uint32_t irq_state = save_and_disable_interrupts();
    const bool pending = g_usb_rx_wakeup;
    g_usb_rx_wakeup = false;
    restore_interrupts(irq_state);
    return pending;
}

int64_t wakeup_alarm_callback(alarm_id_t, void* user_data) {
    *static_cast<volatile bool*>(user_data) = true;
    return 0;
}

void wait_for_next_tick(drivers::Buttons& buttons, uint64_t sleep_us) {
    if (sleep_us == 0) {
        const uint32_t irq_state = save_and_disable_interrupts();
        if (!buttons.consume_wakeup_pending() && !consume_usb_rx_pending()) {
            __wfi();
        }
        restore_interrupts(irq_state);
        return;
    }

    volatile bool alarm_fired = false;
    const alarm_id_t alarm_id =
        add_alarm_in_us(sleep_us, &wakeup_alarm_callback, const_cast<bool*>(&alarm_fired), true);

    while (true) {
        const uint32_t irq_state = save_and_disable_interrupts();
        if (alarm_fired || buttons.consume_wakeup_pending() || consume_usb_rx_pending()) {
            restore_interrupts(irq_state);
            break;
        }
        __wfi();
        restore_interrupts(irq_state);
    }

    if (alarm_id >= 0 && !alarm_fired) {
        cancel_alarm(alarm_id);
    }
}

}  // namespace

int main() {
    board::Board board;
    drivers::DisplayMatrix display;
    drivers::Buttons buttons;
    drivers::PwmPiezoDriver piezo;
    drivers::LightSensor light_sensor;
    drivers::Ds3231 rtc;
    drivers::FlashConfigStore config_store;
    PicoTtyIo tty_io;

    app::SystemRuntime runtime(board,
                               display,
                               buttons,
                               piezo,
                               light_sensor,
                               rtc,
                               config_store,
                               tty_io,
                               FIRMWARE_NAME,
                               FIRMWARE_VERSION);
    runtime.init(time_us_64());
    stdio_set_chars_available_callback(&on_usb_chars_available, nullptr);

    while (true) {
        runtime.tick(time_us_64());
        wait_for_next_tick(buttons, runtime.next_wakeup_interval_us());
    }

    return 0;
}
