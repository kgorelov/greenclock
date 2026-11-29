#include <array>
#include <cstdio>

#include "board/board.hpp"
#include "drivers/buttons.hpp"
#include "drivers/display_matrix.hpp"
#include "pico/stdlib.h"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;

// 4x7 glyphs (LSB = leftmost pixel, 7 rows for y=1..7), matching Waveshare orientation.
constexpr std::array<uint8_t, 7> kGlyph1 = {0x04, 0x06, 0x04, 0x04, 0x04, 0x04, 0x0E};
constexpr std::array<uint8_t, 7> kGlyph2 = {0x06, 0x09, 0x08, 0x04, 0x02, 0x01, 0x0F};
constexpr std::array<uint8_t, 7> kGlyph3 = {0x06, 0x09, 0x08, 0x06, 0x08, 0x09, 0x06};
constexpr std::array<uint8_t, 7> kGlyph4 = {0x08, 0x0C, 0x0A, 0x09, 0x0F, 0x08, 0x08};
constexpr std::array<uint8_t, 7> kGlyphColon = {0x00, 0x03, 0x03, 0x00, 0x03, 0x03, 0x00};

const char* button_name(drivers::Button button) {
    switch (button) {
        case drivers::Button::Set:
            return "SET";
        case drivers::Button::Up:
            return "UP";
        case drivers::Button::Down:
            return "DOWN";
    }
    return "?";
}

const char* event_type_name(drivers::ButtonEventType type) {
    switch (type) {
        case drivers::ButtonEventType::Press:
            return "Press";
        case drivers::ButtonEventType::Release:
            return "Release";
        case drivers::ButtonEventType::Click:
            return "Click";
        case drivers::ButtonEventType::LongPress:
            return "LongPress";
        case drivers::ButtonEventType::Repeat:
            return "Repeat";
    }
    return "?";
}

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

void draw_test_pattern(drivers::DisplayMatrix& display) {
    display.clear();

    // Top row (y = 0): weekday indicators (Mon, Wed, Sun).
    display.set_pixel(3, 0, true);
    display.set_pixel(4, 0, true);
    display.set_pixel(9, 0, true);
    display.set_pixel(10, 0, true);
    display.set_pixel(21, 0, true);
    display.set_pixel(22, 0, true);

    // Main 22x7 character viewport (x = 2..23, y = 1..7): "12:34".
    draw_glyph_4x7(display, 0, kGlyph1);
    draw_glyph_4x7(display, 5, kGlyph2);
    draw_glyph_4x7(display, 10, kGlyphColon);
    draw_glyph_4x7(display, 13, kGlyph3);
    draw_glyph_4x7(display, 18, kGlyph4);

    display.present_if_dirty();
}

void set_button_indicator(drivers::DisplayMatrix& display, drivers::Button button, bool on) {
    int y = 0;
    switch (button) {
        case drivers::Button::Set:
            y = 0;  // Move indicator
            break;
        case drivers::Button::Up:
            y = 5;  // CountUp indicator
            break;
        case drivers::Button::Down:
            y = 2;  // CountDown indicator
            break;
    }
    display.set_pixel(0, y, on);
    display.set_pixel(1, y, on);
}

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();
    display.set_brightness(128);
    draw_test_pattern(display);

    drivers::Buttons buttons;
    buttons.begin();

    bool led_on = false;
    bool was_usb_connected = false;
    uint64_t last_led_toggle_us = time_us_64();

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            std::printf("[buttons] Milestone 2 input monitor ready\n");
        }
        was_usb_connected = usb_connected;

        buttons.poll(now_us);
        drivers::ButtonEvent event{};
        while (buttons.pop_event(event)) {
            if (event.type == drivers::ButtonEventType::Press) {
                set_button_indicator(display, event.button, true);
            } else if (event.type == drivers::ButtonEventType::Release) {
                set_button_indicator(display, event.button, false);
            }

            if (usb_connected) {
                std::printf("[button] t=%llums %-4s %s\n",
                            static_cast<unsigned long long>(event.timestamp_us / 1000),
                            button_name(event.button),
                            event_type_name(event.type));
            }
        }

        if ((now_us - last_led_toggle_us) >= kLedToggleIntervalUs) {
            last_led_toggle_us = now_us;
            led_on = !led_on;
            board.set_status_led(led_on);
        }

        display.present_if_dirty();
        tight_loop_contents();
    }

    return 0;
}
