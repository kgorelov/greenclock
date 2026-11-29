#include "drivers/buttons.hpp"

#include <array>

#include "board_pico_clock_green.hpp"
#include "hardware/gpio.h"

namespace drivers {

Buttons::Buttons(ButtonConfig config) : state_machine_(config) {}

void Buttons::begin() {
    const std::array<uint32_t, ButtonStateMachine::kButtonCount> pins = {
        board::kPinButtonSet,
        board::kPinButtonUp,
        board::kPinButtonDown,
    };
    for (uint32_t pin : pins) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
}

void Buttons::poll(uint64_t now_us) {
    const std::array<bool, ButtonStateMachine::kButtonCount> raw_pressed = {
        read_pin_pressed(board::kPinButtonSet),
        read_pin_pressed(board::kPinButtonUp),
        read_pin_pressed(board::kPinButtonDown),
    };
    state_machine_.update(raw_pressed, now_us);
}

bool Buttons::pop_event(ButtonEvent& out) {
    return state_machine_.pop_event(out);
}

bool Buttons::read_pin_pressed(uint32_t pin) {
    const bool level = gpio_get(pin);
    return board::kButtonActiveLow ? !level : level;
}

}  // namespace drivers
