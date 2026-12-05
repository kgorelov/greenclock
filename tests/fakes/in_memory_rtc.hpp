#pragma once

#include "drivers/interfaces/i_rtc.hpp"

namespace tests {

/**
 * In-memory fake RTC implementing IRtc for host unit tests.
 */
class InMemoryRtc final : public drivers::IRtc {
public:
    InMemoryRtc() = default;
    explicit InMemoryRtc(const drivers::DateTime& initial_time, float initial_temp_c = 23.5f)
        : time_(initial_time), temp_c_(initial_temp_c) {}

    bool begin() override {
        last_error_ = begin_ok_ ? drivers::RtcError::None : drivers::RtcError::I2cError;
        return begin_ok_;
    }

    bool read(drivers::DateTime& out) override {
        if (!read_ok_) {
            last_error_ = drivers::RtcError::I2cError;
            return false;
        }
        out = time_;
        last_error_ = drivers::RtcError::None;
        return true;
    }

    bool set(const drivers::DateTime& value) override {
        if (!set_ok_) {
            last_error_ = drivers::RtcError::I2cError;
            return false;
        }
        time_ = value;
        last_error_ = drivers::RtcError::None;
        return true;
    }

    bool read_temperature_c(float& out) override {
        if (!temp_ok_) {
            last_error_ = drivers::RtcError::I2cError;
            return false;
        }
        out = temp_c_;
        last_error_ = drivers::RtcError::None;
        return true;
    }

    drivers::RtcError last_error() const override { return last_error_; }

    void set_time_value(const drivers::DateTime& dt) { time_ = dt; }
    void set_temperature_value(float temp_c) { temp_c_ = temp_c; }
    void set_faults(bool begin_ok, bool read_ok, bool set_ok, bool temp_ok) {
        begin_ok_ = begin_ok;
        read_ok_ = read_ok;
        set_ok_ = set_ok;
        temp_ok_ = temp_ok;
    }

private:
    drivers::DateTime time_{2026, 11, 29, 7, 14, 0, 0};
    float temp_c_ = 23.5f;
    bool begin_ok_ = true;
    bool read_ok_ = true;
    bool set_ok_ = true;
    bool temp_ok_ = true;
    drivers::RtcError last_error_ = drivers::RtcError::None;
};

}  // namespace tests
