#include <array>
#include <cstdio>

#include "board/board.hpp"
#include "drivers/display_matrix.hpp"
#include "pico/stdlib.h"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;
constexpr uint64_t kBrightnessStepIntervalUs = 2'500'000;
constexpr std::array<uint8_t, 3> kTestBrightnessLevels = {255, 96, 24};

// 4x7 glyphs (LSB = leftmost pixel, 7 rows for y=1..7), matching Waveshare orientation.
constexpr std::array<uint8_t, 7> kGlyph1 = {0x04, 0x06, 0x04, 0x04, 0x04, 0x04, 0x0E};
constexpr std::array<uint8_t, 7> kGlyph2 = {0x06, 0x09, 0x08, 0x04, 0x02, 0x01, 0x0F};
constexpr std::array<uint8_t, 7> kGlyph3 = {0x06, 0x09, 0x08, 0x06, 0x08, 0x09, 0x06};
constexpr std::array<uint8_t, 7> kGlyph4 = {0x08, 0x0C, 0x0A, 0x09, 0x0F, 0x08, 0x08};
constexpr std::array<uint8_t, 7> kGlyphColon = {0x00, 0x03, 0x03, 0x00, 0x03, 0x03, 0x00};

void draw_glyph_4x7(drivers::DisplayMatrix& display, int viewport_x, const std::array<uint8_t, 7>& rows) {
    const int base_x = board::kTextViewportX + viewport_x;
    for (int r = 0; r < 7; ++r) {
        const uint8_t bits = rows[static_cast<size_t>(r)];
        for (int c = 0; c < 4; ++c) {
            if ((bits & (1u << c)) != 0) {
                display.set_pixel(base_x + c, board::kTextViewportY + r, true);
            }
        }
    }
}

void draw_milestone1_test_pattern(drivers::DisplayMatrix& display) {
    display.clear();

    // Top row (y = 0): weekday indicators (Mon, Wed, Sun).
    display.set_pixel(3, 0, true);
    display.set_pixel(4, 0, true);
    display.set_pixel(9, 0, true);
    display.set_pixel(10, 0, true);
    display.set_pixel(21, 0, true);
    display.set_pixel(22, 0, true);

    // Left status columns (x = 0..1): Alarm (y = 1, x = 0..1) and Celsius (y = 3, x = 1).
    display.set_pixel(0, 1, true);
    display.set_pixel(1, 1, true);
    display.set_pixel(1, 3, true);

    // Main 22x7 character viewport (x = 2..23, y = 1..7): "12:34".
    draw_glyph_4x7(display, 0, kGlyph1);
    draw_glyph_4x7(display, 5, kGlyph2);
    draw_glyph_4x7(display, 10, kGlyphColon);
    draw_glyph_4x7(display, 13, kGlyph3);
    draw_glyph_4x7(display, 18, kGlyph4);

    display.present_if_dirty();
}

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();
    draw_milestone1_test_pattern(display);

    size_t brightness_idx = 0;
    display.set_brightness(kTestBrightnessLevels[brightness_idx]);

    bool led_on = false;
    bool was_usb_connected = false;
    uint64_t last_led_toggle_us = time_us_64();
    uint64_t last_brightness_step_us = last_led_toggle_us;

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            std::printf("[display] Milestone 1 test pattern active (brightness=%u)\n",
                        kTestBrightnessLevels[brightness_idx]);
        }
        was_usb_connected = usb_connected;

        if ((now_us - last_led_toggle_us) >= kLedToggleIntervalUs) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        if ((now_us - last_brightness_step_us) >= kBrightnessStepIntervalUs) {
            last_brightness_step_us = now_us;
            brightness_idx = (brightness_idx + 1) % kTestBrightnessLevels.size();
            const uint8_t level = kTestBrightnessLevels[brightness_idx];
            display.set_brightness(level);
            if (usb_connected) {
                std::printf("[display] brightness=%u\n", level);
            }
        }

        display.present_if_dirty();
        tight_loop_contents();
    }

    return 0;
}
