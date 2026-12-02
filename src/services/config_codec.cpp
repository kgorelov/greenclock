#include "services/config_codec.hpp"

#include <cstring>

namespace services {

namespace {

constexpr uint32_t kConfigMagic = 0x50434731u;  // "PCG1"
constexpr uint16_t kConfigVersion = 2;
constexpr uint16_t kPayloadLength = 20;

bool is_valid_step_percent(uint8_t percent) {
    return percent >= 10 && percent <= 100 && (percent % 10u) == 0;
}

}  // namespace

uint8_t brightness_percent_to_level(uint8_t percent) {
    if (percent <= 10) {
        return 26;
    }
    if (percent >= 100) {
        return 255;
    }
    return static_cast<uint8_t>((static_cast<uint16_t>(percent) * 255u + 50u) / 100u);
}

uint8_t level_to_brightness_percent(uint8_t level) {
    const int raw_pct = (static_cast<int>(level) * 100 + 127) / 255;
    int stepped = ((raw_pct + 5) / 10) * 10;
    if (stepped < 10) {
        stepped = 10;
    } else if (stepped > 100) {
        stepped = 100;
    }
    return static_cast<uint8_t>(stepped);
}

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
    rec.button_sound_enabled = cfg.button_sound_enabled ? 1u : 0u;
    rec.hourly_chime_enabled = cfg.hourly_chime_enabled ? 1u : 0u;
    rec.brightness_mode = static_cast<uint8_t>(cfg.brightness_mode);
    rec.brightness_percent = cfg.brightness_percent;
    rec.night_enabled = cfg.night_mode.enabled ? 1u : 0u;
    rec.night_start_hour = cfg.night_mode.start_hour;
    rec.night_start_minute = cfg.night_mode.start_minute;
    rec.night_end_hour = cfg.night_mode.end_hour;
    rec.night_end_minute = cfg.night_mode.end_minute;
    rec.temp_unit = static_cast<uint8_t>(cfg.temp_unit);
    rec.time_format = static_cast<uint8_t>(cfg.time_format);
    rec.alarm_volume_percent = cfg.alarm_volume_percent;
    rec.alarm_melody_index = cfg.alarm_melody_index;
    rec.alarm_enabled = cfg.alarm0.enabled ? 1u : 0u;
    rec.alarm_hour = cfg.alarm0.hour;
    rec.alarm_minute = cfg.alarm0.minute;
    rec.alarm_weekday_mask = cfg.alarm0.weekday_mask;
    rec.reserved[0] = 0;
    rec.reserved[1] = 0;
    rec.reserved[2] = 0;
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

    if (rec.button_sound_enabled > 1 ||
        rec.hourly_chime_enabled > 1 ||
        rec.brightness_mode > static_cast<uint8_t>(BrightnessMode::Auto) ||
        !is_valid_step_percent(rec.brightness_percent) ||
        rec.night_enabled > 1 ||
        rec.night_start_hour > 23 ||
        rec.night_start_minute > 59 ||
        rec.night_end_hour > 23 ||
        rec.night_end_minute > 59 ||
        rec.temp_unit > static_cast<uint8_t>(TempUnit::Fahrenheit) ||
        rec.time_format > static_cast<uint8_t>(TimeFormat::Hour12) ||
        !is_valid_step_percent(rec.alarm_volume_percent) ||
        rec.alarm_melody_index >= SoundService::kAlarmPatternCount ||
        rec.alarm_enabled > 1 ||
        rec.alarm_hour > 23 ||
        rec.alarm_minute > 59 ||
        rec.alarm_weekday_mask == 0 ||
        (rec.alarm_weekday_mask & 0x80u) != 0) {
        return false;
    }

    out.button_sound_enabled = (rec.button_sound_enabled != 0);
    out.hourly_chime_enabled = (rec.hourly_chime_enabled != 0);
    out.brightness_mode = static_cast<BrightnessMode>(rec.brightness_mode);
    out.brightness_percent = rec.brightness_percent;
    out.night_mode.enabled = (rec.night_enabled != 0);
    out.night_mode.start_hour = rec.night_start_hour;
    out.night_mode.start_minute = rec.night_start_minute;
    out.night_mode.end_hour = rec.night_end_hour;
    out.night_mode.end_minute = rec.night_end_minute;
    out.temp_unit = static_cast<TempUnit>(rec.temp_unit);
    out.time_format = static_cast<TimeFormat>(rec.time_format);
    out.alarm_volume_percent = rec.alarm_volume_percent;
    out.alarm_melody_index = rec.alarm_melody_index;
    out.alarm0.enabled = (rec.alarm_enabled != 0);
    out.alarm0.hour = rec.alarm_hour;
    out.alarm0.minute = rec.alarm_minute;
    out.alarm0.weekday_mask = rec.alarm_weekday_mask;
    return true;
}

}  // namespace services
