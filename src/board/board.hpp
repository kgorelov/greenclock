#pragma once

#include <cstdint>

namespace board {

/**
 * Owns early board-level GPIO, stdio, and safe peripheral idle state setup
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
