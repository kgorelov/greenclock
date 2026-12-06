#include "domain/string_utils.hpp"

#include <cctype>

namespace domain {

namespace {

char to_lower_ascii(char ch) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
}

bool parse_uint_digits(std::string_view s, uint32_t& out) {
    if (s.empty()) {
        return false;
    }
    uint32_t val = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
        if (val > 400'000'000u) {
            return false;
        }
        val = val * 10u + static_cast<uint32_t>(c - '0');
    }
    out = val;
    return true;
}

}  // namespace

std::string_view trim(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool eq_ci(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (to_lower_ascii(a[i]) != to_lower_ascii(b[i])) {
            return false;
        }
    }
    return true;
}

bool starts_with_ci(std::string_view str, std::string_view prefix) {
    if (prefix.size() > str.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (to_lower_ascii(str[i]) != to_lower_ascii(prefix[i])) {
            return false;
        }
    }
    return true;
}

bool parse_bool(std::string_view s, bool& out) {
    if (s.empty()) {
        return false;
    }
    if (eq_ci(s, "o")) {
        return false;  // Ambiguous between "on" and "off"
    }
    if (starts_with_ci("on", s) || eq_ci(s, "true") || eq_ci(s, "1") || starts_with_ci("yes", s)) {
        out = true;
        return true;
    }
    if (starts_with_ci("off", s) || eq_ci(s, "false") || eq_ci(s, "0") || starts_with_ci("no", s)) {
        out = false;
        return true;
    }
    return false;
}

bool parse_u16_range(std::string_view s, uint16_t min_v, uint16_t max_v, uint16_t& out) {
    uint32_t v = 0;
    if (!parse_uint_digits(s, v) || v < min_v || v > max_v) {
        return false;
    }
    out = static_cast<uint16_t>(v);
    return true;
}

bool parse_i32_range(std::string_view s, int32_t min_v, int32_t max_v, int32_t& out) {
    if (s.empty()) {
        return false;
    }
    bool negative = false;
    if (s.front() == '-') {
        negative = true;
        s.remove_prefix(1);
    } else if (s.front() == '+') {
        s.remove_prefix(1);
    }
    uint32_t mag = 0;
    if (!parse_uint_digits(s, mag)) {
        return false;
    }
    const int64_t signed_val = negative ? -static_cast<int64_t>(mag) : static_cast<int64_t>(mag);
    if (signed_val < min_v || signed_val > max_v) {
        return false;
    }
    out = static_cast<int32_t>(signed_val);
    return true;
}

bool parse_percent_step(std::string_view s, uint8_t& out) {
    if (!s.empty() && s.back() == '%') {
        s.remove_suffix(1);
    }
    uint16_t v = 0;
    if (!parse_u16_range(s, 10, 100, v) || (v % 10u) != 0) {
        return false;
    }
    out = static_cast<uint8_t>(v);
    return true;
}

bool parse_hhmm(std::string_view s, int& hh, int& mm) {
    int ss = 0;
    bool has_sec = false;
    if (!parse_hhmm_or_hhmmss(s, hh, mm, ss, has_sec)) {
        return false;
    }
    return !has_sec;
}

bool parse_hhmm_or_hhmmss(std::string_view s, int& hh, int& mm, int& ss, bool& has_sec) {
    const size_t c1 = s.find(':');
    if (c1 == std::string_view::npos) {
        return false;
    }
    const std::string_view h_part = s.substr(0, c1);
    const std::string_view rest = s.substr(c1 + 1);
    const size_t c2 = rest.find(':');

    uint16_t h = 0;
    uint16_t m = 0;
    uint16_t sec = 0;

    if (c2 == std::string_view::npos) {
        if (!parse_u16_range(h_part, 0, 23, h) || !parse_u16_range(rest, 0, 59, m)) {
            return false;
        }
        hh = static_cast<int>(h);
        mm = static_cast<int>(m);
        ss = 0;
        has_sec = false;
        return true;
    }

    const std::string_view m_part = rest.substr(0, c2);
    const std::string_view s_part = rest.substr(c2 + 1);
    if (!parse_u16_range(h_part, 0, 23, h) ||
        !parse_u16_range(m_part, 0, 59, m) ||
        !parse_u16_range(s_part, 0, 59, sec)) {
        return false;
    }
    hh = static_cast<int>(h);
    mm = static_cast<int>(m);
    ss = static_cast<int>(sec);
    has_sec = true;
    return true;
}

}  // namespace domain
