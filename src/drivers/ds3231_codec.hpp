#pragma once

#include <array>
#include <cstdint>

#include "domain/time_types.hpp"

namespace drivers {

using domain::DateTime;
using domain::compute_weekday;
using domain::days_in_month;
using domain::is_leap_year;
using domain::is_valid_datetime;

bool bcd_to_dec(uint8_t bcd, uint8_t& out);
bool dec_to_bcd(uint8_t dec, uint8_t& out);

bool decode_ds3231_registers(const std::array<uint8_t, 7>& regs, DateTime& out);
bool encode_ds3231_registers(const DateTime& dt, std::array<uint8_t, 7>& out);

float decode_ds3231_temperature_c(uint8_t msb, uint8_t lsb);

}  // namespace drivers
