#include "drivers/ds3231_codec.hpp"

#include <cstddef>

namespace drivers {

bool bcd_to_dec(uint8_t bcd, uint8_t& out) {
    const uint8_t hi = (bcd >> 4) & 0x0Fu;
    const uint8_t lo = bcd & 0x0Fu;
    if (hi > 9 || lo > 9) {
        return false;
    }
    out = static_cast<uint8_t>(hi * 10u + lo);
    return true;
}

bool dec_to_bcd(uint8_t dec, uint8_t& out) {
    if (dec > 99) {
        return false;
    }
    out = static_cast<uint8_t>(((dec / 10u) << 4) | (dec % 10u));
    return true;
}

bool decode_ds3231_registers(const std::array<uint8_t, 7>& regs, DateTime& out) {
    uint8_t sec = 0;
    uint8_t min = 0;
    uint8_t dow = 0;
    uint8_t dom = 0;
    uint8_t mon = 0;
    uint8_t yr = 0;

    if (!bcd_to_dec(regs[0] & 0x7Fu, sec) ||
        !bcd_to_dec(regs[1] & 0x7Fu, min) ||
        !bcd_to_dec(regs[3] & 0x07u, dow) ||
        !bcd_to_dec(regs[4] & 0x3Fu, dom) ||
        !bcd_to_dec(regs[5] & 0x1Fu, mon) ||
        !bcd_to_dec(regs[6], yr)) {
        return false;
    }

    uint8_t hr = 0;
    if ((regs[2] & 0x40u) != 0) {
        // 12-hour mode: bits 4..0 hold 1..12, bit 5 is PM.
        if (!bcd_to_dec(regs[2] & 0x1Fu, hr) || hr < 1 || hr > 12) {
            return false;
        }
        const bool is_pm = (regs[2] & 0x20u) != 0;
        if (hr == 12) {
            hr = is_pm ? 12 : 0;
        } else if (is_pm) {
            hr = static_cast<uint8_t>(hr + 12u);
        }
    } else {
        // 24-hour mode: bits 5..0 hold 0..23.
        if (!bcd_to_dec(regs[2] & 0x3Fu, hr)) {
            return false;
        }
    }

    DateTime candidate{};
    candidate.year = 2000 + static_cast<int>(yr);
    candidate.month = static_cast<int>(mon);
    candidate.day = static_cast<int>(dom);
    candidate.weekday = static_cast<int>(dow);
    candidate.hour = static_cast<int>(hr);
    candidate.minute = static_cast<int>(min);
    candidate.second = static_cast<int>(sec);

    if (!is_valid_datetime(candidate)) {
        return false;
    }

    out = candidate;
    return true;
}

bool encode_ds3231_registers(const DateTime& dt, std::array<uint8_t, 7>& out) {
    if (!is_valid_datetime(dt)) {
        return false;
    }
    return dec_to_bcd(static_cast<uint8_t>(dt.second), out[0]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.minute), out[1]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.hour), out[2]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.weekday), out[3]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.day), out[4]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.month), out[5]) &&
           dec_to_bcd(static_cast<uint8_t>(dt.year - 2000), out[6]);
}

float decode_ds3231_temperature_c(uint8_t msb, uint8_t lsb) {
    const int16_t whole = static_cast<int8_t>(msb);
    const int16_t quarter = static_cast<int16_t>((lsb >> 6) & 0x03u);
    return static_cast<float>(whole * 4 + quarter) * 0.25f;
}

}  // namespace drivers
