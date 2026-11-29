#pragma once

#include <cstdint>

#include "drivers/ds3231.hpp"

namespace services {

/**
 * Maintains cached wall-clock time and temperature, synchronizing periodically
 * from the DS3231 RTC without blocking the UI or display scan.
 */
class ClockService {
public:
    static constexpr uint64_t kSyncIntervalUs = 1'000'000;

    explicit ClockService(drivers::Ds3231& rtc);

    void init(uint64_t now_us);
    void process(uint64_t now_us);

    bool get_time(drivers::DateTime& out) const;
    bool set_time(const drivers::DateTime& value);
    bool get_temperature_c(float& out) const;

    bool is_valid() const { return valid_; }
    bool has_fault() const { return fault_; }
    drivers::RtcError last_error() const { return rtc_.last_error(); }

private:
    void sync_from_rtc(uint64_t now_us);

    drivers::Ds3231& rtc_;
    drivers::DateTime cached_time_{};
    float temperature_c_ = 0.0f;
    bool valid_ = false;
    bool temp_valid_ = false;
    bool fault_ = false;
    uint64_t last_sync_us_ = 0;
};

}  // namespace services
