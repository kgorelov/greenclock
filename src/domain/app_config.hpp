#pragma once

#include <cstddef>
#include <cstdint>

#include "domain/temperature.hpp"
#include "domain/time_types.hpp"

namespace domain {

inline constexpr size_t kAlarmMelodyCount = 8;

enum class BrightnessMode : uint8_t {
    Manual = 0,
    Auto = 1,
};

constexpr bool is_valid_step_percent(uint8_t percent) {
    return percent >= 10 && percent <= 100 && (percent % 10u) == 0;
}

struct NightModeConfig {
    bool enabled = false;
    uint8_t start_hour = 23;
    uint8_t start_minute = 0;
    uint8_t end_hour = 7;
    uint8_t end_minute = 0;

    constexpr bool is_valid() const {
        return start_hour <= 23 && start_minute <= 59 &&
               end_hour <= 23 && end_minute <= 59;
    }
};

constexpr bool operator==(const NightModeConfig& a, const NightModeConfig& b) {
    return a.enabled == b.enabled &&
           a.start_hour == b.start_hour &&
           a.start_minute == b.start_minute &&
           a.end_hour == b.end_hour &&
           a.end_minute == b.end_minute;
}

constexpr bool operator!=(const NightModeConfig& a, const NightModeConfig& b) {
    return !(a == b);
}

struct Alarm {
    bool enabled = false;
    uint8_t hour = 7;
    uint8_t minute = 0;
    uint8_t weekday_mask = weekday_mask::kAll;  // Bit 0=Monday .. Bit 6=Sunday

    constexpr bool is_valid() const {
        return hour <= 23 && minute <= 59 && weekday_mask::is_valid(weekday_mask);
    }
};

constexpr bool operator==(const Alarm& a, const Alarm& b) {
    return a.enabled == b.enabled &&
           a.hour == b.hour &&
           a.minute == b.minute &&
           a.weekday_mask == b.weekday_mask;
}

constexpr bool operator!=(const Alarm& a, const Alarm& b) {
    return !(a == b);
}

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

    constexpr bool is_valid() const {
        return (brightness_mode == BrightnessMode::Manual || brightness_mode == BrightnessMode::Auto) &&
               is_valid_step_percent(brightness_percent) &&
               night_mode.is_valid() &&
               (temp_unit == TempUnit::Celsius || temp_unit == TempUnit::Fahrenheit) &&
               (time_format == TimeFormat::Hour24 || time_format == TimeFormat::Hour12) &&
               is_valid_step_percent(alarm_volume_percent) &&
               alarm_melody_index < kAlarmMelodyCount &&
               alarm0.is_valid();
    }
};

constexpr bool operator==(const AppConfig& a, const AppConfig& b) {
    return a.button_sound_enabled == b.button_sound_enabled &&
           a.hourly_chime_enabled == b.hourly_chime_enabled &&
           a.brightness_mode == b.brightness_mode &&
           a.brightness_percent == b.brightness_percent &&
           a.night_mode == b.night_mode &&
           a.temp_unit == b.temp_unit &&
           a.time_format == b.time_format &&
           a.alarm_volume_percent == b.alarm_volume_percent &&
           a.alarm_melody_index == b.alarm_melody_index &&
           a.alarm0 == b.alarm0;
}

constexpr bool operator!=(const AppConfig& a, const AppConfig& b) {
    return !(a == b);
}

}  // namespace domain
