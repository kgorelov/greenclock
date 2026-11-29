#include "services/brightness_service.hpp"

namespace services {

namespace {

// Board LDR characteristics: higher 12-bit ADC value means darker ambient light.
constexpr uint16_t kAdcBrightThreshold = 800;
constexpr uint16_t kAdcDarkThreshold = 3200;
constexpr int kOutputHysteresis = 6;

}  // namespace

BrightnessService::BrightnessService(drivers::ILightSensor& sensor) : sensor_(sensor) {}

void BrightnessService::set_mode(BrightnessMode mode) {
    mode_ = mode;
    if (mode_ == BrightnessMode::Manual) {
        current_level_ = manual_level_;
    } else {
        filter_initialized_ = false;
        last_sample_us_ = 0;
    }
}

void BrightnessService::set_manual_level(uint8_t level) {
    if (level < kMinBrightness) {
        level = kMinBrightness;
    }
    manual_level_ = level;
    if (mode_ == BrightnessMode::Manual) {
        current_level_ = manual_level_;
    }
}

uint8_t BrightnessService::map_adc_to_brightness(uint16_t raw_adc) {
    if (raw_adc <= kAdcBrightThreshold) {
        return kMaxBrightness;
    }
    if (raw_adc >= kAdcDarkThreshold) {
        return kMinBrightness;
    }
    const uint32_t span_adc = kAdcDarkThreshold - kAdcBrightThreshold;
    const uint32_t span_level = kMaxBrightness - kMinBrightness;
    const uint32_t offset = raw_adc - kAdcBrightThreshold;
    const uint32_t scaled = (offset * span_level) / span_adc;
    return static_cast<uint8_t>(kMaxBrightness - scaled);
}

void BrightnessService::process(uint64_t now_us, NightBrightnessState night_state) {
    if (night_state == NightBrightnessState::Blanked) {
        current_level_ = 0;
        return;
    }
    if (night_state == NightBrightnessState::WakeDim10) {
        current_level_ = 26;  // ~10% brightness
        return;
    }

    if (mode_ == BrightnessMode::Manual) {
        current_level_ = manual_level_;
        return;
    }

    if (filter_initialized_ && (now_us - last_sample_us_) < kSampleIntervalUs) {
        return;
    }
    last_sample_us_ = now_us;

    uint16_t raw = 0;
    if (!sensor_.read_raw(raw)) {
        return;
    }

    if (!filter_initialized_) {
        filtered_adc_ = raw;
        filter_initialized_ = true;
        current_level_ = map_adc_to_brightness(raw);
        return;
    }

    // Exponential moving average (alpha = 0.25) to smooth transient shadows.
    filtered_adc_ = (filtered_adc_ * 3u + raw) / 4u;
    const uint8_t target = map_adc_to_brightness(static_cast<uint16_t>(filtered_adc_));

    const int diff = static_cast<int>(target) - static_cast<int>(current_level_);
    if (diff >= kOutputHysteresis || diff <= -kOutputHysteresis ||
        target == kMinBrightness || target == kMaxBrightness) {
        current_level_ = target;
    }
}

}  // namespace services
