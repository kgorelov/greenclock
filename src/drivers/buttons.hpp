#pragma once

#include <cstdint>

#include "drivers/button_state_machine.hpp"

namespace drivers {

/**
 * Hardware button driver for SET (GP2), UP (GP17), and DOWN (GP15).
 * Polls active-low GPIOs and delegates debouncing/event generation to ButtonStateMachine.
 */
class Buttons {
public:
    explicit Buttons(ButtonConfig config = {});

    void begin();
    void poll(uint64_t now_us);
    void inject_event(const ButtonEvent& event);
    bool pop_event(ButtonEvent& out);
    bool has_active_state() const { return state_machine_.has_active_state(); }
    bool consume_wakeup_pending();

private:
    static bool read_pin_pressed(uint32_t pin);

    ButtonStateMachine state_machine_;
};

}  // namespace drivers
