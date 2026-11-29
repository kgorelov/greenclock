#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"

namespace services {

struct AppConfig {
    BrightnessMode brightness_mode = BrightnessMode::Manual;
    uint8_t manual_brightness = 128;
    Alarm alarm0{};
};

struct StoredConfigRecord {
    uint32_t magic;
    uint16_t version;
    uint16_t payload_length;
    uint8_t brightness_mode;
    uint8_t manual_brightness;
    uint8_t alarm_enabled;
    uint8_t alarm_hour;
    uint8_t alarm_minute;
    uint8_t alarm_weekday_mask;
    uint8_t reserved[2];
    uint32_t crc32;
};

static_assert(sizeof(StoredConfigRecord) == 20, "Unexpected StoredConfigRecord size");

uint32_t compute_crc32(const uint8_t* data, size_t len);
void serialize_config(const AppConfig& cfg, std::array<uint8_t, 256>& page_out);
bool deserialize_config(const uint8_t* data, size_t len, AppConfig& out);

}  // namespace services
