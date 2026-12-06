#include "services/loop_frequency_meter.hpp"

#include <algorithm>

namespace services {

namespace {

uint32_t compute_millihz(uint64_t ticks, uint64_t duration_us) {
    if (duration_us == 0 || ticks == 0) {
        return 0;
    }
    const uint64_t num = ticks * 1'000'000'000ULL + (duration_us / 2ULL);
    const uint64_t val = num / duration_us;
    return static_cast<uint32_t>(std::min<uint64_t>(val, UINT32_MAX));
}

}  // namespace

void LoopFrequencyMeter::record_tick(uint64_t now_us) {
    ++total_ticks_;

    if (!initialized_) {
        initialized_ = true;
        current_start_us_ = now_us;
        current_ticks_ = 0;
        return;
    }

    if (now_us < current_start_us_) {
        current_start_us_ = now_us;
        current_ticks_ = 0;
        return;
    }

    ++current_ticks_;
    const uint64_t elapsed_us = now_us - current_start_us_;
    if (elapsed_us >= kBucketUs) {
        push_bucket(current_ticks_, elapsed_us);
        recent_1s_millihz_ = compute_millihz(current_ticks_, elapsed_us);
        current_start_us_ = now_us;
        current_ticks_ = 0;
    }

    update_cached_rates(now_us);
}

void LoopFrequencyMeter::push_bucket(uint32_t ticks, uint64_t duration_us) {
    const uint32_t clamped_us =
        static_cast<uint32_t>(std::min<uint64_t>(duration_us, UINT32_MAX));

    if (count_ >= kWindowCapacity) {
        const Bucket& oldest = buckets_[head_];
        sum_ticks_ -= oldest.ticks;
        sum_duration_us_ -= oldest.duration_us;
        head_ = (head_ + 1) % kWindowCapacity;
        --count_;
    }

    buckets_[tail_] = Bucket{ticks, clamped_us};
    tail_ = (tail_ + 1) % kWindowCapacity;
    ++count_;
    sum_ticks_ += ticks;
    sum_duration_us_ += clamped_us;

    while (count_ > 1 && sum_duration_us_ > kWindowUs) {
        const Bucket& oldest = buckets_[head_];
        if ((sum_duration_us_ - oldest.duration_us) < kWindowUs && count_ <= 60) {
            break;
        }
        sum_ticks_ -= oldest.ticks;
        sum_duration_us_ -= oldest.duration_us;
        head_ = (head_ + 1) % kWindowCapacity;
        --count_;
    }
}

void LoopFrequencyMeter::update_cached_rates(uint64_t now_us) {
    const uint64_t partial_us = (now_us >= current_start_us_) ? (now_us - current_start_us_) : 0ULL;
    const uint64_t total_window_ticks = sum_ticks_ + current_ticks_;
    const uint64_t total_window_us = sum_duration_us_ + partial_us;

    avg_millihz_ = compute_millihz(total_window_ticks, total_window_us);
    if (count_ == 0 && partial_us > 0) {
        recent_1s_millihz_ = avg_millihz_;
    }
}

uint32_t LoopFrequencyMeter::window_seconds() const {
    return static_cast<uint32_t>((sum_duration_us_ + 500'000ULL) / 1'000'000ULL);
}

}  // namespace services
