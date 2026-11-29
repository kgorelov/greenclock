#include "services/temp_history_service.hpp"

namespace services {

bool TempHistoryService::HourKey::equals(const drivers::DateTime& dt) const {
    return valid && year == dt.year && month == dt.month && day == dt.day && hour == dt.hour;
}

void TempHistoryService::HourKey::set_from(const drivers::DateTime& dt) {
    valid = true;
    year = dt.year;
    month = dt.month;
    day = dt.day;
    hour = dt.hour;
}

void TempHistoryService::process(const drivers::DateTime* current_time,
                                 bool temp_valid,
                                 float temp_c,
                                 uint64_t now_us) {
    if (!temp_valid || current_time == nullptr) {
        return;
    }

    if (has_sampled_ && (now_us - last_sample_us_) < kSampleIntervalUs &&
        current_hour_.equals(*current_time)) {
        return;
    }

    if (!current_hour_.valid) {
        current_hour_.set_from(*current_time);
    } else if (!current_hour_.equals(*current_time)) {
        if (accum_count_ > 0) {
            push_completed_hour(accum_sum_c_ / static_cast<float>(accum_count_));
        }
        current_hour_.set_from(*current_time);
        accum_sum_c_ = 0.0f;
        accum_count_ = 0;
    }

    accum_sum_c_ += temp_c;
    ++accum_count_;
    has_sampled_ = true;
    last_sample_us_ = now_us;
}

size_t TempHistoryService::get_history(std::array<float, kMaxBuckets>& out) const {
    const bool has_live = (accum_count_ > 0);
    const size_t total = (ring_count_ + (has_live ? 1u : 0u));
    const size_t count = (total > kMaxBuckets) ? kMaxBuckets : total;
    if (count == 0) {
        return 0;
    }

    const size_t completed_to_copy = has_live ? (count - 1u) : count;
    const size_t skip = ring_count_ - completed_to_copy;
    const size_t oldest = (ring_count_ < kMaxBuckets) ? 0u : ring_head_;

    for (size_t i = 0; i < completed_to_copy; ++i) {
        const size_t idx = (oldest + skip + i) % kMaxBuckets;
        out[i] = ring_[idx];
    }
    if (has_live) {
        out[completed_to_copy] = accum_sum_c_ / static_cast<float>(accum_count_);
    }
    return count;
}

void TempHistoryService::push_completed_hour(float avg_c) {
    ring_[ring_head_] = avg_c;
    ring_head_ = (ring_head_ + 1u) % kMaxBuckets;
    if (ring_count_ < kMaxBuckets) {
        ++ring_count_;
    }
}

}  // namespace services
