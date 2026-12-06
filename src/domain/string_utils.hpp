#pragma once

#include <cstdint>
#include <string_view>

namespace domain {

std::string_view trim(std::string_view sv);
bool eq_ci(std::string_view a, std::string_view b);
bool starts_with_ci(std::string_view str, std::string_view prefix);

bool parse_bool(std::string_view s, bool& out);
bool parse_u16_range(std::string_view s, uint16_t min_v, uint16_t max_v, uint16_t& out);
bool parse_i32_range(std::string_view s, int32_t min_v, int32_t max_v, int32_t& out);
bool parse_percent_step(std::string_view s, uint8_t& out);
bool parse_hhmm(std::string_view s, int& hh, int& mm);
bool parse_hhmm_or_hhmmss(std::string_view s, int& hh, int& mm, int& ss, bool& has_sec);

}  // namespace domain
