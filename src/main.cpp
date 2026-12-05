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

    while (true) {
        runtime.tick(time_us_64());
        __wfi();
    }

    return 0;
}
