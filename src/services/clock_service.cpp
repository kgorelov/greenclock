#include "services/clock_service.hpp"

#include "pico/time.h"

namespace services {

ClockService::ClockService(drivers::Ds3231& rtc) : rtc_(rtc) {}

void ClockService::init(uint64_t now_us) {
    if (!rtc_.begin()) {
        valid_ = false;
        fault_ = true;
        last_sync_us_ = now_us;
        return;
    }
    sync_from_rtc(now_us);
}

void ClockService::process(uint64_t now_us) {
    if ((now_us - last_sync_us_) >= kSyncIntervalUs) {
        sync_from_rtc(now_us);
    }
}

bool ClockService::get_time(drivers::DateTime& out) const {
    if (!valid_) {
        return false;
    }
    out = cached_time_;
    return true;
}

bool ClockService::set_time(const drivers::DateTime& value) {
    if (!rtc_.set(value)) {
        fault_ = true;
        return false;
    }
    cached_time_ = value;
    valid_ = true;
    fault_ = false;
    last_sync_us_ = time_us_64();
    return true;
}

bool ClockService::get_temperature_c(float& out) const {
    if (!temp_valid_) {
        return false;
    }
    out = temperature_c_;
    return true;
}

void ClockService::sync_from_rtc(uint64_t now_us) {
    last_sync_us_ = now_us;

    drivers::DateTime dt{};
    if (rtc_.read(dt)) {
        cached_time_ = dt;
        valid_ = true;
        fault_ = false;
    } else {
        // Preserve last known good time on transient I2C error, but flag the fault.
        fault_ = true;
    }

    float temp = 0.0f;
    if (rtc_.read_temperature_c(temp)) {
        temperature_c_ = temp;
        temp_valid_ = true;
    }
}

}  // namespace services
