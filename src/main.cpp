#include <array>
#include <cstdio>
#include <cstring>

#include "board/board.hpp"
#include "drivers/buttons.hpp"
#include "drivers/display_matrix.hpp"
#include "drivers/ds3231.hpp"
#include "pico/stdlib.h"

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;
constexpr uint64_t kRtcPollIntervalUs = 1'000'000;

constexpr std::array<std::array<uint8_t, 7>, 10> kDigitGlyphs4x7 = {{
    {0x06, 0x09, 0x09, 0x09, 0x09, 0x09, 0x06},  // 0
    {0x04, 0x06, 0x04, 0x04, 0x04, 0x04, 0x0E},  // 1
    {0x06, 0x09, 0x08, 0x04, 0x02, 0x01, 0x0F},  // 2
    {0x06, 0x09, 0x08, 0x06, 0x08, 0x09, 0x06},  // 3
    {0x08, 0x0C, 0x0A, 0x09, 0x0F, 0x08, 0x08},  // 4
    {0x0F, 0x01, 0x07, 0x08, 0x08, 0x09, 0x06},  // 5
    {0x04, 0x02, 0x01, 0x07, 0x09, 0x09, 0x06},  // 6
    {0x0F, 0x09, 0x04, 0x04, 0x04, 0x04, 0x04},  // 7
    {0x06, 0x09, 0x09, 0x06, 0x09, 0x09, 0x06},  // 8
    {0x06, 0x09, 0x09, 0x0E, 0x08, 0x04, 0x02},  // 9
}};

constexpr std::array<uint8_t, 7> kColonGlyph = {0x00, 0x03, 0x03, 0x00, 0x03, 0x03, 0x00};
constexpr std::array<uint8_t, 7> kDashGlyph = {0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00};

const char* rtc_error_name(drivers::RtcError err) {
    switch (err) {
        case drivers::RtcError::None:
            return "None";
        case drivers::RtcError::I2cTimeout:
            return "I2cTimeout";
        case drivers::RtcError::I2cError:
            return "I2cError";
        case drivers::RtcError::InvalidData:
            return "InvalidData";
        case drivers::RtcError::OscillatorStopped:
            return "OscillatorStopped";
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

void render_rtc_time(drivers::DisplayMatrix& display, const drivers::DateTime& dt, bool valid, bool show_colon) {
    display.clear();

    if (!valid) {
        draw_glyph_4x7(display, 0, kDashGlyph);
        draw_glyph_4x7(display, 5, kDashGlyph);
        draw_glyph_4x7(display, 10, kColonGlyph);
        draw_glyph_4x7(display, 13, kDashGlyph);
        draw_glyph_4x7(display, 18, kDashGlyph);
        display.present_if_dirty();
        return;
    }

    // Weekday indicator on y=0 (1=Mon at x=3..4 .. 7=Sun at x=21..22).
    if (dt.weekday >= 1 && dt.weekday <= 7) {
        const int wx = 3 + (dt.weekday - 1) * 3;
        display.set_pixel(wx, 0, true);
        display.set_pixel(wx + 1, 0, true);
    }

    draw_glyph_4x7(display, 0, kDigitGlyphs4x7[static_cast<size_t>(dt.hour / 10)]);
    draw_glyph_4x7(display, 5, kDigitGlyphs4x7[static_cast<size_t>(dt.hour % 10)]);
    if (show_colon) {
        draw_glyph_4x7(display, 10, kColonGlyph);
    }
    draw_glyph_4x7(display, 13, kDigitGlyphs4x7[static_cast<size_t>(dt.minute / 10)]);
    draw_glyph_4x7(display, 18, kDigitGlyphs4x7[static_cast<size_t>(dt.minute % 10)]);

    display.present_if_dirty();
}

void handle_serial_command(const char* line, drivers::Ds3231& rtc, drivers::DateTime& cached_dt, bool& rtc_valid) {
    int y = 0, m = 0, d = 0, hh = 0, mm = 0, ss = 0;
    if (std::sscanf(line, "SET %d-%d-%d %d:%d:%d", &y, &m, &d, &hh, &mm, &ss) == 6) {
        drivers::DateTime next{};
        next.year = y;
        next.month = m;
        next.day = d;
        next.weekday = drivers::compute_weekday(y, m, d);
        next.hour = hh;
        next.minute = mm;
        next.second = ss;
        if (rtc.set(next)) {
            cached_dt = next;
            rtc_valid = true;
            std::printf("[rtc] time set to %04d-%02d-%02d (dow=%d) %02d:%02d:%02d\n",
                        next.year, next.month, next.day, next.weekday,
                        next.hour, next.minute, next.second);
        } else {
            std::printf("[rtc] set failed: %s\n", rtc_error_name(rtc.last_error()));
        }
    } else if (std::strcmp(line, "HELP") == 0) {
        std::printf("[rtc] commands: SET YYYY-MM-DD HH:MM:SS | HELP\n");
    } else if (line[0] != '\0') {
        std::printf("[rtc] unknown command '%s' (try HELP)\n", line);
    }
}

}  // namespace

int main() {
    board::Board board;
    board.init();

    drivers::DisplayMatrix display;
    display.begin();
    display.set_brightness(128);

    drivers::Buttons buttons;
    buttons.begin();

    drivers::Ds3231 rtc;
    bool rtc_ok = rtc.begin();

    drivers::DateTime current_dt{};
    bool rtc_valid = false;
    if (rtc_ok && rtc.read(current_dt)) {
        rtc_valid = true;
    }

    bool led_on = false;
    bool colon_on = true;
    bool was_usb_connected = false;
    uint64_t last_led_toggle_us = time_us_64();
    uint64_t last_rtc_poll_us = last_led_toggle_us;

    render_rtc_time(display, current_dt, rtc_valid, colon_on);

    char cmd_buf[64]{};
    size_t cmd_len = 0;

    while (true) {
        const uint64_t now_us = time_us_64();

        const bool usb_connected = board.is_usb_serial_connected();
        if (usb_connected && !was_usb_connected) {
            board.print_boot_banner();
            std::printf("[rtc] Milestone 3 ready. Type 'SET YYYY-MM-DD HH:MM:SS' or 'HELP'.\n");
            if (rtc.oscillator_stopped()) {
                std::printf("[rtc] WARNING: Oscillator Stop Flag (OSF) set; time needs to be set.\n");
            }
        }
        was_usb_connected = usb_connected;

        // Non-blocking USB serial command reader.
        int ch = getchar_timeout_us(0);
        while (ch != PICO_ERROR_TIMEOUT) {
            if (ch == '\r' || ch == '\n') {
                cmd_buf[cmd_len] = '\0';
                handle_serial_command(cmd_buf, rtc, current_dt, rtc_valid);
                cmd_len = 0;
                render_rtc_time(display, current_dt, rtc_valid, colon_on);
            } else if (cmd_len + 1 < sizeof(cmd_buf)) {
                cmd_buf[cmd_len++] = static_cast<char>(ch);
            }
            ch = getchar_timeout_us(0);
        }

        buttons.poll(now_us);
        drivers::ButtonEvent event{};
        while (buttons.pop_event(event)) {
            if (usb_connected && event.type == drivers::ButtonEventType::Click) {
                std::printf("[button] click id=%u\n", static_cast<unsigned>(event.button));
            }
        }

        if ((now_us - last_rtc_poll_us) >= kRtcPollIntervalUs) {
            last_rtc_poll_us = now_us;
            colon_on = !colon_on;

            drivers::DateTime dt{};
            float temp_c = 0.0f;
            if (rtc.read(dt)) {
                current_dt = dt;
                rtc_valid = true;
                const bool temp_ok = rtc.read_temperature_c(temp_c);
                if (usb_connected) {
                    if (temp_ok) {
                        std::printf("[rtc] %04d-%02d-%02d (dow=%d) %02d:%02d:%02d | %.2f C\n",
                                    dt.year, dt.month, dt.day, dt.weekday,
                                    dt.hour, dt.minute, dt.second,
                                    static_cast<double>(temp_c));
                    } else {
                        std::printf("[rtc] %04d-%02d-%02d (dow=%d) %02d:%02d:%02d | temp err=%s\n",
                                    dt.year, dt.month, dt.day, dt.weekday,
                                    dt.hour, dt.minute, dt.second,
                                    rtc_error_name(rtc.last_error()));
                    }
                }
            } else {
                if (usb_connected) {
                    std::printf("[rtc] read error: %s\n", rtc_error_name(rtc.last_error()));
                }
            }

            render_rtc_time(display, current_dt, rtc_valid, colon_on);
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
