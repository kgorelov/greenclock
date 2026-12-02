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
using services::TempUnit;
using services::TimeFormat;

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

void test_config_v2_defaults_roundtrip_and_validation() {
    AppConfig defaults{};
    assert(!defaults.button_sound_enabled);
    assert(!defaults.hourly_chime_enabled);
    assert(defaults.brightness_mode == BrightnessMode::Auto);
    assert(defaults.brightness_percent == 50);
    assert(!defaults.night_mode.enabled);
    assert(defaults.night_mode.start_hour == 23);
    assert(defaults.night_mode.end_hour == 7);
    assert(defaults.temp_unit == TempUnit::Celsius);
    assert(defaults.time_format == TimeFormat::Hour24);
    assert(defaults.alarm_volume_percent == 80);
    assert(defaults.alarm_melody_index == 0);

    AppConfig in{};
    in.button_sound_enabled = true;
    in.hourly_chime_enabled = true;
    in.brightness_mode = BrightnessMode::Manual;
    in.brightness_percent = 70;
    in.night_mode.enabled = true;
    in.night_mode.start_hour = 22;
    in.night_mode.start_minute = 30;
    in.night_mode.end_hour = 6;
    in.night_mode.end_minute = 45;
    in.temp_unit = TempUnit::Fahrenheit;
    in.time_format = TimeFormat::Hour12;
    in.alarm_volume_percent = 90;
    in.alarm_melody_index = 7;
    in.alarm0.enabled = true;
    in.alarm0.hour = 6;
    in.alarm0.minute = 45;
    in.alarm0.weekday_mask = 0x1F;

    std::array<uint8_t, 256> page{};
    serialize_config(in, page);

    AppConfig out{};
    assert(deserialize_config(page.data(), page.size(), out));
    assert(out.button_sound_enabled == in.button_sound_enabled);
    assert(out.hourly_chime_enabled == in.hourly_chime_enabled);
    assert(out.brightness_mode == in.brightness_mode);
    assert(out.brightness_percent == in.brightness_percent);
    assert(out.night_mode.enabled == in.night_mode.enabled);
    assert(out.night_mode.start_hour == in.night_mode.start_hour);
    assert(out.night_mode.start_minute == in.night_mode.start_minute);
    assert(out.night_mode.end_hour == in.night_mode.end_hour);
    assert(out.night_mode.end_minute == in.night_mode.end_minute);
    assert(out.temp_unit == in.temp_unit);
    assert(out.time_format == in.time_format);
    assert(out.alarm_volume_percent == in.alarm_volume_percent);
    assert(out.alarm_melody_index == in.alarm_melody_index);
    assert(out.alarm0.enabled == in.alarm0.enabled);
    assert(out.alarm0.hour == in.alarm0.hour);
    assert(out.alarm0.minute == in.alarm0.minute);
    assert(out.alarm0.weekday_mask == in.alarm0.weekday_mask);

    // Invalid brightness_percent (not a 10% step) -> must fail.
    AppConfig bad_pct = in;
    bad_pct.brightness_percent = 55;
    serialize_config(bad_pct, page);
    assert(!deserialize_config(page.data(), page.size(), out));

    // Invalid melody index -> must fail.
    AppConfig bad_melody = in;
    bad_melody.alarm_melody_index = 8;
    serialize_config(bad_melody, page);
    assert(!deserialize_config(page.data(), page.size(), out));

    // Flip a payload byte -> CRC mismatch must fail.
    serialize_config(in, page);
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
    test_config_v2_defaults_roundtrip_and_validation();

    std::printf("All brightness and config codec tests passed.\n");
    return 0;
}
