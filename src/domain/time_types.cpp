#include "domain/time_types.hpp"

#include <array>
#include <cstddef>

#include "domain/math_utils.hpp"
#include "domain/string_utils.hpp"

namespace domain {

int days_in_month(int year, int month) {
    static constexpr std::array<int, 12> kDays = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
    };
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return kDays[static_cast<size_t>(month - 1)];
}

int compute_weekday(int year, int month, int day) {
    // Sakamoto's algorithm returns 0=Sunday .. 6=Saturday.
    static constexpr std::array<int, 12> kOffsets = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) {
        year -= 1;
    }
    const int w = (year + year / 4 - year / 100 + year / 400 +
                   kOffsets[static_cast<size_t>(month - 1)] + day) % 7;
    return (w == 0) ? 7 : w;  // Convert to 1=Monday .. 7=Sunday
}

bool is_valid_datetime(const DateTime& dt) {
    if (dt.year < 2000 || dt.year > 2099) {
        return false;
    }
    if (dt.month < 1 || dt.month > 12) {
        return false;
    }
    const int max_day = days_in_month(dt.year, dt.month);
    if (dt.day < 1 || dt.day > max_day) {
        return false;
    }
    if (dt.weekday < 1 || dt.weekday > 7) {
        return false;
    }
    if (dt.hour < 0 || dt.hour > 23) {
        return false;
    }
    if (dt.minute < 0 || dt.minute > 59) {
        return false;
    }
    if (dt.second < 0 || dt.second > 59) {
        return false;
    }
    return true;
}

namespace weekday_mask {

const char* preset_name(uint8_t mask) {
    if (mask == kAll) {
        return "all";
    }
    if (mask == kWeekdays) {
        return "weekdays";
    }
    if (mask == kWeekends) {
        return "weekends";
    }
    return "custom";
}

const char* preset_short_label(uint8_t mask) {
    if (mask == kWeekdays) {
        return "M-F";
    }
    if (mask == kWeekends) {
        return "S-S";
    }
    return "ALL";
}

uint8_t cycle_preset(uint8_t current, int delta) {
    static constexpr std::array<uint8_t, 3> kPresets = {kAll, kWeekdays, kWeekends};
    int idx = 0;
    if (current == kWeekdays) {
        idx = 1;
    } else if (current == kWeekends) {
        idx = 2;
    }
    idx = wrap_range(idx + delta, 0, 2);
    return kPresets[static_cast<size_t>(idx)];
}

bool parse_preset(std::string_view s, uint8_t& out) {
    if (s.empty()) {
        return false;
    }
    if (starts_with_ci("all", s)) {
        out = kAll;
        return true;
    }
    if (starts_with_ci("weekdays", s) || eq_ci(s, "m-f")) {
        if (eq_ci(s, "w") || eq_ci(s, "we") || eq_ci(s, "wee") || eq_ci(s, "week")) {
            return false;  // Ambiguous between weekdays and weekends
        }
        out = kWeekdays;
        return true;
    }
    if (starts_with_ci("weekends", s) || eq_ci(s, "s-s")) {
        out = kWeekends;
        return true;
    }
    return false;
}

}  // namespace weekday_mask

}  // namespace domain
