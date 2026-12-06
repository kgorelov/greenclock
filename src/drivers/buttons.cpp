#include "drivers/buttons.hpp"

#include <array>

#include "board/board.hpp"
#include "board_pico_clock_green.hpp"
#include "hardware/gpio.h"
#include "hardware/sync.h"

namespace drivers {

namespace {

volatile bool g_button_irq_wakeup = false;

void on_button_gpio_irq(uint, uint32_t) {
    g_button_irq_wakeup = true;
}

}  // namespace

Buttons::Buttons(ButtonConfig config) : state_machine_(config) {}

void Buttons::begin() {
    const std::array<uint32_t, ButtonStateMachine::kButtonCount> pins = {
        board::kPinButtonBack,
        board::kPinButtonNext,
        board::kPinButtonSelect,
    };
    const uint32_t edge_mask = GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE;
    for (size_t i = 0; i < pins.size(); ++i) {
        board::init_input_pin_pullup(pins[i]);
        if (i == 0) {
            gpio_set_irq_enabled_with_callback(pins[i], edge_mask, true, &on_button_gpio_irq);
        } else {
            gpio_set_irq_enabled(pins[i], edge_mask, true);
        }
    }
}

bool Buttons::consume_wakeup_pending() {
    const uint32_t irq_state = save_and_disable_interrupts();
    const bool pending = g_button_irq_wakeup;
    g_button_irq_wakeup = false;
    restore_interrupts(irq_state);
    return pending;
}

void Buttons::poll(uint64_t now_us) {
    const std::array<bool, ButtonStateMachine::kButtonCount> raw_pressed = {
        read_pin_pressed(board::kPinButtonBack),
        read_pin_pressed(board::kPinButtonNext),
        read_pin_pressed(board::kPinButtonSelect),
    };
    state_machine_.update(raw_pressed, now_us);
}

void Buttons::inject_event(const ButtonEvent& event) {
    state_machine_.inject_event(event);
}

bool Buttons::pop_event(ButtonEvent& out) {
    return state_machine_.pop_event(out);
}

bool Buttons::read_pin_pressed(uint32_t pin) {
    const bool level = gpio_get(pin);
    return board::kButtonActiveLow ? !level : level;
}

}  // namespace drivers
