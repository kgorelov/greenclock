#include "drivers/buzzer.hpp"

#include "board_pico_clock_green.hpp"
#include "hardware/gpio.h"

namespace drivers {

void Buzzer::begin() {
    gpio_init(board::kPinBuzzer);
    gpio_put(board::kPinBuzzer, 0);
    gpio_set_dir(board::kPinBuzzer, GPIO_OUT);
    active_ = false;
}

void Buzzer::start() {
    gpio_put(board::kPinBuzzer, 1);
    active_ = true;
}

void Buzzer::stop() {
    gpio_put(board::kPinBuzzer, 0);
    active_ = false;
}

}  // namespace drivers
