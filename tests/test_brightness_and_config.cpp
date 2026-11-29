#include <array>
#include <cassert>
#include <cstdio>

#include "drivers/light_sensor.hpp"
#include "services/brightness_service.hpp"
#include "services/config_codec.hpp"

using services::AppConfig;
using services::BrightnessMode;
using services::BrightnessService;
using services::deserialize_config;
using services::serialize_config;

namespace {

class MockLightSensor final : public drivers::ILightSensor {
public:
    bool read_raw(uint16_t& value) override {
        value = raw_value;
        return ok;
    }

    uint16_t raw_value = 2000;
    bool ok = true;
};

void test_adc_mapping() {
    assert(BrightnessService::map_adc_to_brightness(0) == BrightnessService::kMaxBrightness);
    assert(BrightnessService::map_adc_to_brightness(800) == BrightnessService::kMaxBrightness);
    assert(BrightnessService::map_adc_to_brightness(3200) == BrightnessService::kMinBrightness);
    assert(BrightnessService::map_adc_to_brightness(4095) == BrightnessService::kMinBrightness);

    const uint8_t mid = BrightnessService::map_adc_to_brightness(2000);
    assert(mid > BrightnessService::kMinBrightness && mid < BrightnessService::kMaxBrightness);
}

void test_auto_brightness_smoothing_and_hysteresis() {
    MockLightSensor sensor;
    sensor.raw_value = 2000;
    BrightnessService svc(sensor);
    svc.set_mode(BrightnessMode::Auto);

    svc.process(0);
    const uint8_t initial = svc.current_level();

    // Small fluctuation within hysteresis should not change output.
    sensor.raw_value = 2030;
    svc.process(BrightnessService::kSampleIntervalUs);
    assert(svc.current_level() == initial);

    // Large shift to bright light should move output toward max over samples.
    sensor.raw_value = 400;
    for (uint64_t t = 2; t <= 10; ++t) {
        svc.process(t * BrightnessService::kSampleIntervalUs);
    }
    assert(svc.current_level() > initial);
    assert(svc.current_level() == BrightnessService::kMaxBrightness);
}

void test_config_roundtrip_and_corruption() {
    AppConfig in{};
    in.brightness_mode = BrightnessMode::Auto;
    in.manual_brightness = 176;
    in.alarm0.enabled = true;
    in.alarm0.hour = 6;
    in.alarm0.minute = 45;
    in.alarm0.weekday_mask = 0x1F;

    std::array<uint8_t, 256> page{};
    serialize_config(in, page);

    AppConfig out{};
    assert(deserialize_config(page.data(), page.size(), out));
    assert(out.brightness_mode == in.brightness_mode);
    assert(out.manual_brightness == in.manual_brightness);
    assert(out.alarm0.enabled == in.alarm0.enabled);
    assert(out.alarm0.hour == in.alarm0.hour);
    assert(out.alarm0.minute == in.alarm0.minute);
    assert(out.alarm0.weekday_mask == in.alarm0.weekday_mask);

    // Flip a payload byte -> CRC mismatch must fail.
    page[8] ^= 0x01u;
    assert(!deserialize_config(page.data(), page.size(), out));

    // Erased flash (0xFF) must fail.
    page.fill(0xFFu);
    assert(!deserialize_config(page.data(), page.size(), out));
}

}  // namespace

int main() {
    test_adc_mapping();
    test_auto_brightness_smoothing_and_hysteresis();
    test_config_roundtrip_and_corruption();

    std::printf("All brightness and config codec tests passed.\n");
    return 0;
}
