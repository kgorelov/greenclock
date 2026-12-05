#pragma once

#include "domain/app_config.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound/sound_service.hpp"

namespace services {

/**
 * Single source of truth for loading, applying, and persisting AppConfig
 * across all runtime services.
 */
class SettingsCoordinator {
public:
    SettingsCoordinator(BrightnessService& brightness,
                        SoundService& sound,
                        AlarmService& alarm,
                        NightModeService& night_mode,
                        ConfigService& config_service,
                        AppConfig& config);

    bool load_and_apply();
    void apply();
    bool save_and_apply(bool persist = true);
    void sync_ui_mute();

    AppConfig& config() { return config_; }
    const AppConfig& config() const { return config_; }

private:
    BrightnessService& brightness_;
    SoundService& sound_;
    AlarmService& alarm_;
    NightModeService& night_mode_;
    ConfigService& config_service_;
    AppConfig& config_;
};

}  // namespace services
