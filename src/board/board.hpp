#pragma once

#include <cstdint>

namespace board {

void init_output_pin(uint32_t pin, bool initial_level);
void init_input_pin_pullup(uint32_t pin);

/**
 * Owns early board-level safe peripheral idle state, stdio, and diagnostics
 * for the Waveshare Pico-Clock-Green shield.
 */
class Board {
public:
    void init();

    void set_status_led(bool on);

    bool is_usb_serial_connected() const;

    void print_boot_banner() const;
};

}  // namespace board
