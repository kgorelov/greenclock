#pragma once

#include <cstdint>

namespace drivers {

class ILightSensor {
public:
    virtual bool read_raw(uint16_t& value) = 0;
    virtual ~ILightSensor() = default;
};

/**
 * ADC driver for the onboard LDR ambient-light sensor (GP26 / ADC0).
 * Higher 12-bit readings (0..4095) correspond to darker ambient conditions.
 */
class LightSensor final : public ILightSensor {
public:
    void begin();
    bool read_raw(uint16_t& value) override;
};

}  // namespace drivers
