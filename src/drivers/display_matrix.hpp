#pragma once

#include <array>
#include <cstdint>

#include "board_pico_clock_green.hpp"
#include "drivers/interfaces/i_display_matrix.hpp"
#include "pico/time.h"

namespace drivers {

/**
 * Low-level driver for the Waveshare Pico-Clock-Green 24x8 multiplexed LED matrix.
 *
 * Uses SPI1 (with software byte bit-reversal for LSB-first shift-register order),
 * GPIO control for LE and row address (A0..A2), hardware PWM on active-low OE
 * for flicker-free brightness control, and a 1 kHz repeating hardware timer for
 * continuous 8-row scanning (125 Hz frame rate).
 */
class DisplayMatrix final : public IDisplayMatrix {
public:
    void begin();
    void clear() override;
    void set_pixel(int x, int y, bool on) override;
    void set_row(int y, uint32_t bits) override;
    void set_brightness(uint8_t level);
    void present_if_dirty();
    bool is_scan_running() const { return scan_running_; }

private:
    static bool scan_timer_callback(repeating_timer_t* rt);
    void start_scan();
    void stop_scan();
    void scan_step();

    Framebuffer back_buffer_{};
    Framebuffer front_buffer_{};
    bool dirty_ = false;
    bool scan_running_ = false;
    uint8_t brightness_ = 0;
    uint8_t current_row_ = 0;

    uint32_t oe_pwm_slice_ = 0;
    uint32_t oe_pwm_channel_ = 0;
    repeating_timer_t scan_timer_{};
};

}  // namespace drivers
