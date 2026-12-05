#pragma once

#include <cstdint>
#include <string_view>

namespace domain {

enum class TimeFormat : uint8_t {
    Hour24 = 0,
    Hour12 = 1,
};

struct DateTime {
    int year = 2000;   // Full year (2000..2099 for DS3231)
    int month = 1;     // 1..12
    int day = 1;       // 1..31
    int weekday = 1;   // 1=Monday .. 7=Sunday
    int hour = 0;      // 0..23
    int minute = 0;    // 0..59
    int second = 0;    // 0..59
};

constexpr bool operator==(const DateTime& a, const DateTime& b) {
    return a.year == b.year &&
           a.month == b.month &&
           a.day == b.day &&
           a.weekday == b.weekday &&
           a.hour == b.hour &&
           a.minute == b.minute &&
           a.second == b.second;
}

constexpr bool operator!=(const DateTime& a, const DateTime& b) {
    return !(a == b);
}

struct Hour12Parts {
    int hour = 12;  // 1..12
    bool is_pm = false;
};

constexpr Hour12Parts to_12h(int hour_24) {
    const bool is_pm = (hour_24 >= 12);
    int h = hour_24 % 12;
    if (h == 0) {
        h = 12;
    }
    return {h, is_pm};
}

struct HourKey {
    bool valid = false;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;

    constexpr bool matches(const DateTime& dt) const {
        return valid && year == dt.year && month == dt.month &&
               day == dt.day && hour == dt.hour;
    }

    constexpr void set_from(const DateTime& dt) {
        valid = true;
        year = dt.year;
        month = dt.month;
        day = dt.day;
        hour = dt.hour;
    }
};

struct MinuteKey {
    bool valid = false;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;

    constexpr bool matches(const DateTime& dt) const {
        return valid && year == dt.year && month == dt.month &&
               day == dt.day && hour == dt.hour && minute == dt.minute;
    }

    constexpr void set_from(const DateTime& dt) {
        valid = true;
        year = dt.year;
        month = dt.month;
        day = dt.day;
        hour = dt.hour;
        minute = dt.minute;
    }
};

constexpr bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int days_in_month(int year, int month);

/**
 * Returns weekday in 1..7 (1=Monday .. 7=Sunday) for a valid Gregorian date.
 */
int compute_weekday(int year, int month, int day);

bool is_valid_datetime(const DateTime& dt);

namespace weekday_mask {

inline constexpr uint8_t kAll = 0x7F;
inline constexpr uint8_t kWeekdays = 0x1F;
inline constexpr uint8_t kWeekends = 0x60;

constexpr bool is_valid(uint8_t mask) {
    return mask != 0 && (mask & 0x80u) == 0;
}

constexpr bool includes(uint8_t mask, int weekday_1_to_7) {
    if (weekday_1_to_7 < 1 || weekday_1_to_7 > 7) {
        return false;
    }
    const uint8_t bit = static_cast<uint8_t>(1u << static_cast<unsigned>(weekday_1_to_7 - 1));
    return (mask & bit) != 0;
}

const char* preset_name(uint8_t mask);
const char* preset_short_label(uint8_t mask);
uint8_t cycle_preset(uint8_t current, int delta);
bool parse_preset(std::string_view s, uint8_t& out);

}  // namespace weekday_mask

}  // namespace domain
