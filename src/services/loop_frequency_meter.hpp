#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace services {

/**
 * Tracks main-loop tick frequency using a 60-second sliding window of ~1 s buckets.
 * Zero heap allocation and O(1) amortized update per tick.
 */
class LoopFrequencyMeter {
public:
    static constexpr size_t kWindowCapacity = 64;
    static constexpr uint64_t kWindowUs = 60'000'000ULL;
    static constexpr uint64_t kBucketUs = 1'000'000ULL;

    void record_tick(uint64_t now_us);

    uint32_t avg_millihz() const { return avg_millihz_; }
    uint32_t recent_1s_millihz() const { return recent_1s_millihz_; }
    uint32_t window_seconds() const;
    uint64_t total_ticks() const { return total_ticks_; }

private:
    struct Bucket {
        uint32_t ticks = 0;
        uint32_t duration_us = 0;
    };

    void push_bucket(uint32_t ticks, uint64_t duration_us);
    void update_cached_rates(uint64_t now_us);

    std::array<Bucket, kWindowCapacity> buckets_{};
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t count_ = 0;

    bool initialized_ = false;
    uint64_t current_start_us_ = 0;
    uint32_t current_ticks_ = 0;

    uint64_t sum_ticks_ = 0;
    uint64_t sum_duration_us_ = 0;
    uint64_t total_ticks_ = 0;

    uint32_t avg_millihz_ = 0;
    uint32_t recent_1s_millihz_ = 0;
};

}  // namespace services
