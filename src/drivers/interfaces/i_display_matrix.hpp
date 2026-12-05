#pragma once

#include <array>
#include <cstdint>

#include "board_pico_clock_green.hpp"

namespace drivers {

/**
 * Hardware-independent framebuffer interface for the 24x8 LED matrix.
 */
class IDisplayMatrix {
public:
    static constexpr int kWidth = board::kDisplayWidth;
    static constexpr int kHeight = board::kDisplayHeight;
    using Framebuffer = std::array<uint32_t, kHeight>;

    virtual void clear() = 0;
    virtual void set_pixel(int x, int y, bool on) = 0;
    virtual void set_row(int y, uint32_t bits) = 0;
    virtual ~IDisplayMatrix() = default;
};

}  // namespace drivers
