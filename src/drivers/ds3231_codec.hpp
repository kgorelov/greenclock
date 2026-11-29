#pragma once

#include <array>
#include <cstdint>

namespace drivers {

struct DateTime {
    int year = 2000;   // Full year (2000..2099 for DS3231)
    int month = 1;     // 1..12
    int day = 1;       // 1..31
    int weekday = 1;   // 1=Monday .. 7=Sunday
    int hour = 0;      // 0..23
    int minute = 0;    // 0..59
    int second = 0;    // 0..59
};

bool is_leap_year(int year);
int days_in_month(int year, int month);

/**
 * Returns weekday in 1..7 (1=Monday .. 7=Sunday) for a valid Gregorian date.
 */
int compute_weekday(int year, int month, int day);

bool is_valid_datetime(const DateTime& dt);

bool bcd_to_dec(uint8_t bcd, uint8_t& out);
bool dec_to_bcd(uint8_t dec, uint8_t& out);

bool decode_ds3231_registers(const std::array<uint8_t, 7>& regs, DateTime& out);
bool encode_ds3231_registers(const DateTime& dt, std::array<uint8_t, 7>& out);

float decode_ds3231_temperature_c(uint8_t msb, uint8_t lsb);

}  // namespace drivers
