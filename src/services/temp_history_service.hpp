#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "drivers/ds3231_codec.hpp"

namespace services {

/**
 * Accumulates temperature samples into hourly averages over the last 22 hours
 * (one column per hour for the 22x7 LED matrix histogram).
 */
class TempHistoryService {
public:
    static constexpr size_t kMaxBuckets = 22;
    static constexpr uint64_t kSampleIntervalUs = 60'000'000;

    void process(const drivers::DateTime* current_time, bool temp_valid, float temp_c, uint64_t now_us);

    /**
     * Copies up to kMaxBuckets hourly averages ordered oldest -> newest
     * (including the current in-progress hour as the newest bucket).
     * Returns the number of populated buckets.
     */
    size_t get_history(std::array<float, kMaxBuckets>& out) const;

private:
    struct HourKey {
        bool valid = false;
        int year = 0;
        int month = 0;
        int day = 0;
        int hour = 0;

        bool equals(const drivers::DateTime& dt) const;
        void set_from(const drivers::DateTime& dt);
    };

    void push_completed_hour(float avg_c);

    std::array<float, kMaxBuckets> ring_{};
    size_t ring_count_ = 0;
    size_t ring_head_ = 0;  // Next write position

    HourKey current_hour_{};
    float accum_sum_c_ = 0.0f;
    uint32_t accum_count_ = 0;
    bool has_sampled_ = false;
    uint64_t last_sample_us_ = 0;
};

}  // namespace services
