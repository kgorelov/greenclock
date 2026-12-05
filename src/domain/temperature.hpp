#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace domain {

enum class TempUnit : uint8_t {
    Celsius = 0,
    Fahrenheit = 1,
};

constexpr float celsius_to_fahrenheit(float temp_c) {
    return temp_c * 9.0f / 5.0f + 32.0f;
}

constexpr float convert_temperature(float temp_c, TempUnit unit) {
    return (unit == TempUnit::Fahrenheit) ? celsius_to_fahrenheit(temp_c) : temp_c;
}

constexpr char temp_unit_char(TempUnit unit) {
    return (unit == TempUnit::Fahrenheit) ? 'F' : 'C';
}

inline int format_temperature_display(float temp_c, TempUnit unit, char* buf, size_t cap) {
    const bool is_f = (unit == TempUnit::Fahrenheit);
    const float val = convert_temperature(temp_c, unit);
    const int tenths = static_cast<int>(std::round(val * 10.0f));
    const int whole = tenths / 10;
    const int frac = std::abs(tenths % 10);

    if (!is_f && whole >= 0 && whole <= 99) {
        std::snprintf(buf, cap, "%2d.%dC", whole, frac);
        return 0;  // x_offset for 22x7 matrix viewport
    }
    std::snprintf(buf, cap, "%2d%c", static_cast<int>(std::round(val)), temp_unit_char(unit));
    return 3;
}

inline void format_temperature_whole(float temp_c, TempUnit unit, char* buf, size_t cap) {
    const float val = convert_temperature(temp_c, unit);
    std::snprintf(buf, cap, "%2d%c", static_cast<int>(std::round(val)), temp_unit_char(unit));
}

}  // namespace domain
