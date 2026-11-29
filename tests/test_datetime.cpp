#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "drivers/ds3231_codec.hpp"

using drivers::bcd_to_dec;
using drivers::compute_weekday;
using drivers::DateTime;
using drivers::days_in_month;
using drivers::dec_to_bcd;
using drivers::decode_ds3231_registers;
using drivers::decode_ds3231_temperature_c;
using drivers::encode_ds3231_registers;
using drivers::is_leap_year;
using drivers::is_valid_datetime;

namespace {

void test_bcd_conversion() {
    uint8_t dec = 0;
    assert(bcd_to_dec(0x00, dec) && dec == 0);
    assert(bcd_to_dec(0x59, dec) && dec == 59);
    assert(bcd_to_dec(0x99, dec) && dec == 99);
    assert(!bcd_to_dec(0x0A, dec));
    assert(!bcd_to_dec(0xA0, dec));

    uint8_t bcd = 0;
    assert(dec_to_bcd(0, bcd) && bcd == 0x00);
    assert(dec_to_bcd(26, bcd) && bcd == 0x26);
    assert(dec_to_bcd(99, bcd) && bcd == 0x99);
    assert(!dec_to_bcd(100, bcd));
}

void test_calendar_and_weekday() {
    assert(is_leap_year(2024));
    assert(!is_leap_year(2025));
    assert(!is_leap_year(2100));
    assert(is_leap_year(2000));

    assert(days_in_month(2024, 2) == 29);
    assert(days_in_month(2025, 2) == 28);
    assert(days_in_month(2026, 11) == 30);

    // 2026-11-29 is a Sunday -> 7 in 1=Mon..7=Sun.
    assert(compute_weekday(2026, 11, 29) == 7);
    // 2026-11-30 is a Monday -> 1.
    assert(compute_weekday(2026, 11, 30) == 1);
    // 2024-02-29 is a Thursday -> 4.
    assert(compute_weekday(2024, 2, 29) == 4);
}

void test_encode_decode_24h_roundtrip() {
    DateTime input{};
    input.year = 2026;
    input.month = 11;
    input.day = 29;
    input.weekday = 7;
    input.hour = 23;
    input.minute = 45;
    input.second = 12;

    std::array<uint8_t, 7> regs{};
    assert(encode_ds3231_registers(input, regs));

    DateTime output{};
    assert(decode_ds3231_registers(regs, output));
    assert(output.year == input.year);
    assert(output.month == input.month);
    assert(output.day == input.day);
    assert(output.weekday == input.weekday);
    assert(output.hour == input.hour);
    assert(output.minute == input.minute);
    assert(output.second == input.second);
}

void test_decode_12h_mode() {
    // 12:30:05 PM -> 12:30:05
    std::array<uint8_t, 7> regs_noon = {0x05, 0x30, 0x60 | 0x12, 0x01, 0x01, 0x01, 0x26};
    DateTime dt{};
    assert(decode_ds3231_registers(regs_noon, dt));
    assert(dt.hour == 12);

    // 12:30:05 AM -> 00:30:05
    std::array<uint8_t, 7> regs_midnight = {0x05, 0x30, 0x40 | 0x12, 0x01, 0x01, 0x01, 0x26};
    assert(decode_ds3231_registers(regs_midnight, dt));
    assert(dt.hour == 0);

    // 07:15:00 PM -> 19:15:00
    std::array<uint8_t, 7> regs_pm = {0x00, 0x15, 0x60 | 0x07, 0x01, 0x01, 0x01, 0x26};
    assert(decode_ds3231_registers(regs_pm, dt));
    assert(dt.hour == 19);
}

void test_invalid_datetime_rejected() {
    DateTime bad{};
    bad.year = 2025;
    bad.month = 2;
    bad.day = 29;  // Not a leap year
    bad.weekday = 6;
    bad.hour = 12;
    bad.minute = 0;
    bad.second = 0;
    assert(!is_valid_datetime(bad));

    std::array<uint8_t, 7> bad_regs = {0x60, 0x00, 0x00, 0x01, 0x01, 0x01, 0x26};  // sec=60
    DateTime out{};
    assert(!decode_ds3231_registers(bad_regs, out));
}

void test_temperature_decoding() {
    assert(std::fabs(decode_ds3231_temperature_c(0x19, 0x40) - 25.25f) < 0.001f);
    assert(std::fabs(decode_ds3231_temperature_c(0x00, 0x00) - 0.0f) < 0.001f);
    assert(std::fabs(decode_ds3231_temperature_c(0xFF, 0xC0) - (-0.25f)) < 0.001f);
    assert(std::fabs(decode_ds3231_temperature_c(0xF6, 0x80) - (-9.50f)) < 0.001f);
}

}  // namespace

int main() {
    test_bcd_conversion();
    test_calendar_and_weekday();
    test_encode_decode_24h_roundtrip();
    test_decode_12h_mode();
    test_invalid_datetime_rejected();
    test_temperature_decoding();

    std::printf("All DateTime and DS3231 codec tests passed.\n");
    return 0;
}
