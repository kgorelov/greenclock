#include "ui/canvas.hpp"

#include <cstdio>

#include "board_pico_clock_green.hpp"
#include "ui/font.hpp"

namespace ui {

Canvas::Canvas(drivers::IDisplayMatrix& display) : display_(display) {}

void Canvas::clear() {
    display_.clear();
}

void Canvas::clear_text_area() {
    for (int y = board::kTextViewportY; y < board::kDisplayHeight; ++y) {
        for (int x = board::kTextViewportX; x < board::kDisplayWidth; ++x) {
            display_.set_pixel(x, y, false);
        }
    }
}

void Canvas::pixel(int x, int y, bool on) {
    display_.set_pixel(x, y, on);
}

void Canvas::blit(const drivers::IDisplayMatrix::Framebuffer& rows) {
    for (int y = 0; y < drivers::IDisplayMatrix::kHeight; ++y) {
        display_.set_row(y, rows[static_cast<size_t>(y)]);
    }
}

void Canvas::vline_viewport(int x, int y_top, int y_bottom, bool on) {
    if (x < 0 || x >= board::kTextViewportWidth) {
        return;
    }
    if (y_top > y_bottom) {
        const int tmp = y_top;
        y_top = y_bottom;
        y_bottom = tmp;
    }
    for (int y = y_top; y <= y_bottom; ++y) {
        if (y >= 0 && y < board::kTextViewportHeight) {
            display_.set_pixel(board::kTextViewportX + x, board::kTextViewportY + y, on);
        }
    }
}

int Canvas::glyph(int x, int y, char c) {
    const Glyph& g = get_glyph(c);
    const int abs_x = board::kTextViewportX + x;
    const int abs_y = board::kTextViewportY + y;

    for (int row = 0; row < 7; ++row) {
        const int py = abs_y + row;
        if (py < board::kTextViewportY || py >= board::kDisplayHeight) {
            continue;
        }
        const uint8_t bits = g.rows[static_cast<size_t>(row)];
        for (int col = 0; col < g.width; ++col) {
            const int px = abs_x + col;
            if (px < board::kTextViewportX || px >= board::kDisplayWidth) {
                continue;
            }
            if ((bits & (1u << col)) != 0) {
                display_.set_pixel(px, py, true);
            }
        }
    }
    return g.width;
}

void Canvas::text(int x, int y, const char* value) {
    if (value == nullptr) {
        return;
    }
    int cursor_x = x;
    for (const char* p = value; *p != '\0'; ++p) {
        const int w = glyph(cursor_x, y, *p);
        cursor_x += w + 1;
    }
}

void Canvas::number(int x, int y, int value, unsigned width, bool zero_pad) {
    char buf[16]{};
    if (zero_pad) {
        std::snprintf(buf, sizeof(buf), "%0*d", static_cast<int>(width), value);
    } else {
        std::snprintf(buf, sizeof(buf), "%*d", static_cast<int>(width), value);
    }
    text(x, y, buf);
}

void Canvas::set_indicator(StatusIndicator indicator, bool on) {
    switch (indicator) {
        case StatusIndicator::Move:
            display_.set_pixel(0, 0, on);
            display_.set_pixel(1, 0, on);
            break;
        case StatusIndicator::Alarm:
            display_.set_pixel(0, 1, on);
            display_.set_pixel(1, 1, on);
            break;
        case StatusIndicator::CountDown:
            display_.set_pixel(0, 2, on);
            display_.set_pixel(1, 2, on);
            break;
        case StatusIndicator::Fahrenheit:
            display_.set_pixel(0, 3, on);
            break;
        case StatusIndicator::Celsius:
            display_.set_pixel(1, 3, on);
            break;
        case StatusIndicator::Am:
            display_.set_pixel(0, 4, on);
            break;
        case StatusIndicator::Pm:
            display_.set_pixel(1, 4, on);
            break;
        case StatusIndicator::CountUp:
            display_.set_pixel(0, 5, on);
            display_.set_pixel(1, 5, on);
            break;
        case StatusIndicator::HourlyChime:
            display_.set_pixel(0, 6, on);
            display_.set_pixel(1, 6, on);
            break;
        case StatusIndicator::AutoLight:
            display_.set_pixel(0, 7, on);
            display_.set_pixel(1, 7, on);
            break;
    }
}

void Canvas::set_weekday(int weekday_1_to_7, bool on) {
    if (weekday_1_to_7 < 1 || weekday_1_to_7 > 7) {
        return;
    }
    const int x = 3 + (weekday_1_to_7 - 1) * 3;
    display_.set_pixel(x, 0, on);
    display_.set_pixel(x + 1, 0, on);
}

void Canvas::set_flash_leds(bool on) {
    // Auxiliary / backlight markers documented in Waveshare Pico-Clock-Green row 0
    display_.set_pixel(2, 0, on);
    display_.set_pixel(5, 0, on);
}

}  // namespace ui
