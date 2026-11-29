#pragma once

#include <array>
#include <cstdint>

namespace ui {

struct Glyph {
    uint8_t width;
    std::array<uint8_t, 7> rows;  // 7 rows, LSB = leftmost pixel
};

/**
 * Returns the compact 7-pixel-tall bitmap glyph for an ASCII character.
 */
const Glyph& get_glyph(char c);

}  // namespace ui
