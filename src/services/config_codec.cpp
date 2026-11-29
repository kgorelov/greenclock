#include "services/config_codec.hpp"

#include <cstring>

namespace services {

namespace {

constexpr uint32_t kConfigMagic = 0x50434731u;  // "PCG1"
constexpr uint16_t kConfigVersion = 1;
constexpr uint16_t kPayloadLength = 8;

}  // namespace

uint32_t compute_crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            const uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

void serialize_config(const AppConfig& cfg, std::array<uint8_t, 256>& page_out) {
    page_out.fill(0xFFu);

    StoredConfigRecord rec{};
    rec.magic = kConfigMagic;
    rec.version = kConfigVersion;
    rec.payload_length = kPayloadLength;
    rec.brightness_mode = static_cast<uint8_t>(cfg.brightness_mode);
    rec.manual_brightness = cfg.manual_brightness;
    rec.alarm_enabled = cfg.alarm0.enabled ? 1u : 0u;
    rec.alarm_hour = cfg.alarm0.hour;
    rec.alarm_minute = cfg.alarm0.minute;
    rec.alarm_weekday_mask = cfg.alarm0.weekday_mask;
    rec.reserved[0] = 0;
    rec.reserved[1] = 0;
    rec.crc32 = compute_crc32(reinterpret_cast<const uint8_t*>(&rec),
                              sizeof(StoredConfigRecord) - sizeof(uint32_t));

    std::memcpy(page_out.data(), &rec, sizeof(StoredConfigRecord));
}

bool deserialize_config(const uint8_t* data, size_t len, AppConfig& out) {
    if (data == nullptr || len < sizeof(StoredConfigRecord)) {
        return false;
    }

    StoredConfigRecord rec{};
    std::memcpy(&rec, data, sizeof(StoredConfigRecord));

    if (rec.magic != kConfigMagic || rec.version != kConfigVersion ||
        rec.payload_length != kPayloadLength) {
        return false;
    }

    const uint32_t expected_crc = compute_crc32(
        reinterpret_cast<const uint8_t*>(&rec),
        sizeof(StoredConfigRecord) - sizeof(uint32_t));
    if (rec.crc32 != expected_crc) {
        return false;
    }

    if (rec.brightness_mode > static_cast<uint8_t>(BrightnessMode::Auto) ||
        rec.manual_brightness < BrightnessService::kMinBrightness ||
        rec.alarm_enabled > 1 ||
        rec.alarm_hour > 23 ||
        rec.alarm_minute > 59 ||
        rec.alarm_weekday_mask == 0 ||
        (rec.alarm_weekday_mask & 0x80u) != 0) {
        return false;
    }

    out.brightness_mode = static_cast<BrightnessMode>(rec.brightness_mode);
    out.manual_brightness = rec.manual_brightness;
    out.alarm0.enabled = (rec.alarm_enabled != 0);
    out.alarm0.hour = rec.alarm_hour;
    out.alarm0.minute = rec.alarm_minute;
    out.alarm0.weekday_mask = rec.alarm_weekday_mask;
    return true;
}

}  // namespace services
