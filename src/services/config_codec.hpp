#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"

namespace services {

enum class TempUnit : uint8_t {
    Celsius = 0,
    Fahrenheit = 1,
};

enum class TimeFormat : uint8_t {
    Hour24 = 0,
    Hour12 = 1,
};

struct NightModeConfig {
    bool enabled = false;
    uint8_t start_hour = 23;
    uint8_t start_minute = 0;
    uint8_t end_hour = 7;
    uint8_t end_minute = 0;
};

struct AppConfig {
    bool button_sound_enabled = false;
    bool hourly_chime_enabled = false;
    BrightnessMode brightness_mode = BrightnessMode::Auto;
    uint8_t brightness_percent = 50;  // 10..100 in steps of 10
    NightModeConfig night_mode{};
    TempUnit temp_unit = TempUnit::Celsius;
    TimeFormat time_format = TimeFormat::Hour24;
    uint8_t alarm_volume_percent = 80;  // 10..100 in steps of 10
    uint8_t alarm_melody_index = 0;     // 0..7 (1..4 classic, 5..8 melodies)
    Alarm alarm0{};
};

struct StoredConfigRecord {
    uint32_t magic;
    uint16_t version;
    uint16_t payload_length;
    uint8_t button_sound_enabled;
    uint8_t hourly_chime_enabled;
    uint8_t brightness_mode;
    uint8_t brightness_percent;
    uint8_t night_enabled;
    uint8_t night_start_hour;
    uint8_t night_start_minute;
    uint8_t night_end_hour;
    uint8_t night_end_minute;
    uint8_t temp_unit;
    uint8_t time_format;
    uint8_t alarm_volume_percent;
    uint8_t alarm_melody_index;
    uint8_t alarm_enabled;
    uint8_t alarm_hour;
    uint8_t alarm_minute;
    uint8_t alarm_weekday_mask;
    uint8_t reserved[3];
    uint32_t crc32;
};

static_assert(sizeof(StoredConfigRecord) == 32, "Unexpected StoredConfigRecord size");

uint8_t brightness_percent_to_level(uint8_t percent);
uint8_t level_to_brightness_percent(uint8_t level);

uint32_t compute_crc32(const uint8_t* data, size_t len);
void serialize_config(const AppConfig& cfg, std::array<uint8_t, 256>& page_out);
bool deserialize_config(const uint8_t* data, size_t len, AppConfig& out);

}  // namespace services
