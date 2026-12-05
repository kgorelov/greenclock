#pragma once

#include <cstdint>

namespace domain {

/**
 * Wraps an integer value cyclically into the inclusive range [min_val, max_val].
 */
constexpr int wrap_range(int value, int min_val, int max_val) {
    const int span = max_val - min_val + 1;
    if (span <= 0) {
        return min_val;
    }
    int offset = (value - min_val) % span;
    if (offset < 0) {
        offset += span;
    }
    return min_val + offset;
}

/**
 * Integer linear interpolation from start to end over [0, duration].
 */
constexpr int32_t linear_ramp(int32_t start, int32_t end, uint64_t elapsed, uint64_t duration) {
    if (duration == 0 || elapsed >= duration) {
        return end;
    }
    const int64_t delta = static_cast<int64_t>(end) - static_cast<int64_t>(start);
    return start + static_cast<int32_t>((delta * static_cast<int64_t>(elapsed)) /
                                        static_cast<int64_t>(duration));
}

}  // namespace domain
