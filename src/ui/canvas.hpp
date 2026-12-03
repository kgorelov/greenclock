#pragma once

#include <cstdint>

#include "drivers/display_matrix.hpp"

namespace ui {

enum class StatusIndicator : uint8_t {
    Move,
    Alarm,
    CountDown,
    Fahrenheit,
    Celsius,
    Am,
    Pm,
    CountUp,
    HourlyChime,
    AutoLight,
};

/**
 * Lightweight 2D renderer for the Waveshare Pico-Clock-Green 24x8 matrix.
 *
 * Separates the 22x7 character viewport (x=2..23, y=1..7) from the top-row
 * weekday indicators (y=0) and left-column status flags (x=0..1).
 */
class Canvas {
public:
    explicit Canvas(drivers::DisplayMatrix& display);

    void clear();
    void clear_text_area();

    void pixel(int x, int y, bool on);
    void vline_viewport(int x, int y_top, int y_bottom, bool on = true);
    int glyph(int x, int y, char c);
    void text(int x, int y, const char* value);
    void number(int x, int y, int value, unsigned width, bool zero_pad = true);

    void set_indicator(StatusIndicator indicator, bool on);
    void set_weekday(int weekday_1_to_7, bool on);
    void set_flash_leds(bool on);

private:
    drivers::DisplayMatrix& display_;
};

}  // namespace ui
