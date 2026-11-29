#pragma once

#include <cstdint>

#include "drivers/light_sensor.hpp"

namespace services {

enum class BrightnessMode : uint8_t {
    Manual = 0,
    Auto = 1,
};

enum class NightBrightnessState : uint8_t {
    Normal = 0,
    Blanked = 1,
    WakeDim10 = 2,
};

/**
 * Manages manual and LDR-driven automatic display brightness with EMA smoothing
 * and output hysteresis to prevent visible flicker.
 */
class BrightnessService {
public:
    static constexpr uint64_t kSampleIntervalUs = 250'000;
    static constexpr uint8_t kMinBrightness = 24;
    static constexpr uint8_t kMaxBrightness = 255;

    explicit BrightnessService(drivers::ILightSensor& sensor);

    void set_mode(BrightnessMode mode);
    BrightnessMode mode() const { return mode_; }

    void set_manual_level(uint8_t level);
    uint8_t manual_level() const { return manual_level_; }

    uint8_t current_level() const { return current_level_; }

    void process(uint64_t now_us, NightBrightnessState night_state = NightBrightnessState::Normal);

    static uint8_t map_adc_to_brightness(uint16_t raw_adc);

private:
    drivers::ILightSensor& sensor_;
    BrightnessMode mode_ = BrightnessMode::Manual;
    uint8_t manual_level_ = 128;
    uint8_t current_level_ = 128;

    bool filter_initialized_ = false;
    uint32_t filtered_adc_ = 0;
    uint64_t last_sample_us_ = 0;
};

}  // namespace services
