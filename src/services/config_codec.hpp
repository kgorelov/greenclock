#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "domain/app_config.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"

namespace services {

using domain::AppConfig;
using domain::NightModeConfig;
using domain::TempUnit;
using domain::TimeFormat;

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
