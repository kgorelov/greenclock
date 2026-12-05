#include "services/settings_coordinator.hpp"

#include "services/config_codec.hpp"

namespace services {

SettingsCoordinator::SettingsCoordinator(BrightnessService& brightness,
                                         SoundService& sound,
                                         AlarmService& alarm,
                                         NightModeService& night_mode,
                                         ConfigService& config_service,
                                         AppConfig& config)
    : brightness_(brightness),
      sound_(sound),
      alarm_(alarm),
      night_mode_(night_mode),
      config_service_(config_service),
      config_(config) {}

bool SettingsCoordinator::load_and_apply() {
    const bool loaded = config_service_.load(config_);
    apply();
    return loaded;
}

void SettingsCoordinator::apply() {
    brightness_.set_mode(config_.brightness_mode);
    brightness_.set_manual_level(brightness_percent_to_level(config_.brightness_percent));
    sound_.set_volume_percent(config_.alarm_volume_percent);
    sound_.set_alarm_melody(config_.alarm_melody_index);
    sync_ui_mute();
    alarm_.set_hourly_chime_enabled(config_.hourly_chime_enabled);
    alarm_.set_alarm(0, config_.alarm0);
    night_mode_.set_config(config_.night_mode);
}

bool SettingsCoordinator::save_and_apply(bool persist) {
    apply();
    if (!persist) {
        return true;
    }
    return config_service_.save_if_changed(config_);
}

void SettingsCoordinator::sync_ui_mute() {
    sound_.set_ui_muted(!config_.button_sound_enabled || night_mode_.is_quiet_active());
}

}  // namespace services
