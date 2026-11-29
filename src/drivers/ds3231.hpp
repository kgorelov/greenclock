#pragma once

#include <cstddef>
#include <cstdint>

#include "drivers/ds3231_codec.hpp"

namespace drivers {

enum class RtcError : uint8_t {
    None = 0,
    I2cTimeout,
    I2cError,
    InvalidData,
    OscillatorStopped,
};

/**
 * DS3231 I2C1 RTC driver with bounded-timeout transactions and explicit error reporting.
 */
class Ds3231 {
public:
    bool begin();
    bool read(DateTime& out);
    bool set(const DateTime& value);
    bool read_temperature_c(float& out);

    bool oscillator_stopped() const { return oscillator_stopped_; }
    RtcError last_error() const { return last_error_; }

private:
    bool read_registers(uint8_t start_reg, uint8_t* dst, size_t len);
    bool write_registers(uint8_t start_reg, const uint8_t* src, size_t len);
    bool clear_oscillator_stopped_flag();

    bool oscillator_stopped_ = false;
    RtcError last_error_ = RtcError::None;
};

}  // namespace drivers
