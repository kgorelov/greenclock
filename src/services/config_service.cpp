#include "services/config_service.hpp"

#include <array>

namespace services {

namespace {

bool configs_equal(const AppConfig& a, const AppConfig& b) {
    return a.button_sound_enabled == b.button_sound_enabled &&
           a.hourly_chime_enabled == b.hourly_chime_enabled &&
           a.brightness_mode == b.brightness_mode &&
           a.brightness_percent == b.brightness_percent &&
           a.night_mode.enabled == b.night_mode.enabled &&
           a.night_mode.start_hour == b.night_mode.start_hour &&
           a.night_mode.start_minute == b.night_mode.start_minute &&
           a.night_mode.end_hour == b.night_mode.end_hour &&
           a.night_mode.end_minute == b.night_mode.end_minute &&
           a.temp_unit == b.temp_unit &&
           a.time_format == b.time_format &&
           a.alarm_volume_percent == b.alarm_volume_percent &&
           a.alarm_melody_index == b.alarm_melody_index &&
           a.alarm0.enabled == b.alarm0.enabled &&
           a.alarm0.hour == b.alarm0.hour &&
           a.alarm0.minute == b.alarm0.minute &&
           a.alarm0.weekday_mask == b.alarm0.weekday_mask;
}

}  // namespace

ConfigService::ConfigService(drivers::IConfigStore& store) : store_(store) {}

bool ConfigService::load(AppConfig& out) {
    std::array<uint8_t, drivers::IConfigStore::kPageSize> page{};
    AppConfig loaded{};
    if (!store_.read_page(page.data(), page.size()) ||
        !deserialize_config(page.data(), page.size(), loaded)) {
        out = AppConfig{};
        last_saved_ = out;
        has_loaded_ = false;
        return false;
    }
    out = loaded;
    last_saved_ = loaded;
    has_loaded_ = true;
    return true;
}

bool ConfigService::save_if_changed(const AppConfig& cfg) {
    if (has_loaded_ && configs_equal(cfg, last_saved_)) {
        return true;
    }

    std::array<uint8_t, drivers::IConfigStore::kPageSize> page{};
    serialize_config(cfg, page);

    if (!store_.write_page(page.data(), page.size())) {
        return false;
    }

    last_saved_ = cfg;
    has_loaded_ = true;
    return true;
}

}  // namespace services
