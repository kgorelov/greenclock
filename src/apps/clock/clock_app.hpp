#pragma once

#include <cstdint>

#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/sound/sound_service.hpp"
#include "services/temp_history_service.hpp"
#include "ui/application.hpp"

namespace apps {

/**
 * 6-screen foreground application (Clock, Alarm, Date, Temperature,
 * Temperature History, Settings) with unified Back/Next/Select navigation.
 */
class ClockApp final : public ui::IApplication {
public:
    ClockApp(services::ClockService& clock_service,
             services::AlarmService& alarm_service,
             services::BrightnessService& brightness_service,
             services::SoundService& sound_service,
             services::NightModeService& night_mode_service,
             services::TempHistoryService& temp_history_service,
             services::ConfigService& config_service,
             services::AppConfig& config);

    void on_enter() override;
    void on_exit() override;
    void handle_event(const drivers::ButtonEvent& event) override;
    void process(uint64_t now_us) override;
    void render(ui::Canvas& canvas) override;
    bool needs_render() const override { return dirty_; }
    void mark_dirty() { dirty_ = true; }

private:
    enum class Screen : uint8_t {
        Clock = 0,
        Alarm,
        Date,
        Temperature,
        TempHistory,
        Settings,
    };

    enum class Mode : uint8_t {
        View,
        EditTime,
        EditAlarm,
        EditDate,
        SettingsList,
        EditSetting,
    };

    enum class TimeField : uint8_t { Hour, Minute };
    enum class DateField : uint8_t { Year, Month, Day };
    enum class AlarmField : uint8_t { Enabled, Hour, Minute, Days };

    enum class SettingItem : uint8_t {
        ButtonSounds = 0,
        HourlyBell,
        Brightness,
        NightMode,
        TempUnit,
        AlarmVolume,
        AlarmSound,
        TimeFormat,
    };

    enum class NightEditField : uint8_t {
        Enabled = 0,
        StartHour,
        StartMinute,
        EndHour,
        EndMinute,
    };

    void handle_view_event(const drivers::ButtonEvent& event);
    void handle_edit_time_event(const drivers::ButtonEvent& event);
    void handle_edit_alarm_event(const drivers::ButtonEvent& event);
    void handle_edit_date_event(const drivers::ButtonEvent& event);
    void handle_settings_list_event(const drivers::ButtonEvent& event);
    void handle_edit_setting_event(const drivers::ButtonEvent& event);

    void enter_edit_time(uint64_t now_us);
    void enter_edit_alarm(uint64_t now_us);
    void enter_edit_date(uint64_t now_us);
    void enter_settings_list(uint64_t now_us);
    void enter_edit_setting(uint64_t now_us);

    void adjust_time_field(int delta);
    void adjust_date_field(int delta);
    void adjust_alarm_field(int delta);
    void adjust_setting_value(int delta, uint64_t now_us);

    void commit_time();
    void commit_date();
    void commit_alarm();
    void commit_setting();
    void cancel_setting();
    void apply_config_to_services();

    void render_clock_view(ui::Canvas& canvas);
    void render_alarm_view(ui::Canvas& canvas);
    void render_date_view(ui::Canvas& canvas);
    void render_temperature_view(ui::Canvas& canvas);
    void render_temp_history_view(ui::Canvas& canvas);
    void render_settings_title(ui::Canvas& canvas);
    void render_edit_time(ui::Canvas& canvas);
    void render_edit_alarm(ui::Canvas& canvas);
    void render_edit_date(ui::Canvas& canvas);
    void render_settings_list(ui::Canvas& canvas);
    void render_edit_setting(ui::Canvas& canvas);
    void render_time_hhmm(ui::Canvas& canvas, int hour, int minute, bool show_colon,
                          bool show_hour, bool show_minute) const;

    services::ClockService& clock_service_;
    services::AlarmService& alarm_service_;
    services::BrightnessService& brightness_service_;
    services::SoundService& sound_service_;
    services::NightModeService& night_mode_service_;
    services::TempHistoryService& temp_history_service_;
    services::ConfigService& config_service_;
    services::AppConfig& config_;

    Screen screen_ = Screen::Clock;
    Mode mode_ = Mode::View;
    TimeField time_field_ = TimeField::Hour;
    DateField date_field_ = DateField::Year;
    AlarmField alarm_field_ = AlarmField::Enabled;
    SettingItem setting_item_ = SettingItem::ButtonSounds;
    NightEditField night_field_ = NightEditField::Enabled;

    drivers::DateTime draft_dt_{};
    services::Alarm draft_alarm_{};
    services::AppConfig draft_cfg_{};
    bool draft_brightness_is_auto_ = true;
    int draft_brightness_pct_ = 50;

    bool history_show_value_ = false;
    uint64_t history_value_expire_us_ = 0;

    bool blink_visible_ = true;
    uint64_t last_blink_us_ = 0;
    uint64_t last_interaction_us_ = 0;

    int last_rendered_second_ = -1;
    int last_rendered_minute_ = -1;
    bool last_rendered_valid_ = false;
    bool last_rendered_alarm_enabled_ = false;
    bool last_rendered_alarm_ringing_ = false;
    bool last_rendered_alarm_snoozed_ = false;
    bool last_rendered_blink_visible_ = true;
    bool last_rendered_chime_enabled_ = false;
    bool last_rendered_auto_light_ = false;
    bool dirty_ = true;
};

}  // namespace apps
