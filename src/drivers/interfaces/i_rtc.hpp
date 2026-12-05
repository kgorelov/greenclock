#pragma once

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
 * Hardware-independent interface for real-time clock & temperature access.
 */
class IRtc {
public:
    virtual bool begin() = 0;
    virtual bool read(DateTime& out) = 0;
    virtual bool set(const DateTime& value) = 0;
    virtual bool read_temperature_c(float& out) = 0;
    virtual RtcError last_error() const = 0;
    virtual ~IRtc() = default;
};

}  // namespace drivers
