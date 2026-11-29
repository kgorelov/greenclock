#pragma once

#include <cstdint>

#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "ui/application.hpp"

namespace apps {

/**
 * Foreground clock application supporting live time/date/temperature views,
 * button-driven time/date editing, alarm configuration, and brightness settings.
 */
class ClockApp final : public ui::IApplication {
public:
    ClockApp(services::ClockService& clock_service,
             services::AlarmService& alarm_service,
             services::BrightnessService& brightness_service,
             services::ConfigService& config_service);

    void on_enter() override;
    void on_exit() override;
    void handle_event(const drivers::ButtonEvent& event) override;
    void process(uint64_t now_us) override;
    void render(ui::Canvas& canvas) override;
    bool needs_render() const override { return dirty_; }

private:
    enum class State : uint8_t {
        Home,
        SetTime,
        SetAlarm,
        SetBrightness,
    };

    enum class HomeView : uint8_t {
        Time,
        Date,
        Temperature,
    };

    enum class SetField : uint8_t {
        Hour,
        Minute,
        Year,
        Month,
        Day,
    };

    enum class AlarmField : uint8_t {
        Enabled,
        Hour,
        Minute,
        Days,
    };

    enum class BrightnessField : uint8_t {
        Mode,
        Level,
    };

    void enter_set_time(uint64_t now_us);
    void enter_set_alarm(uint64_t now_us);
    void enter_set_brightness(uint64_t now_us);
    void adjust_draft_field(int delta);
    void adjust_alarm_field(int delta);
    void adjust_brightness_field(int delta);
    void commit_set_time();
    void commit_set_alarm();
    void commit_set_brightness();
    void cancel_set_brightness();
    void persist_current_config();

    services::ClockService& clock_service_;
    services::AlarmService& alarm_service_;
    services::BrightnessService& brightness_service_;
    services::ConfigService& config_service_;

    State state_ = State::Home;
    HomeView home_view_ = HomeView::Time;
    SetField set_field_ = SetField::Hour;
    AlarmField alarm_field_ = AlarmField::Enabled;
    BrightnessField brightness_field_ = BrightnessField::Mode;

    drivers::DateTime draft_{};
    services::Alarm draft_alarm_{};
    services::BrightnessMode saved_brightness_mode_ = services::BrightnessMode::Manual;
    uint8_t saved_manual_brightness_ = 128;
    int draft_brightness_step_ = 3;  // 1..5

    bool blink_visible_ = true;
    uint64_t last_blink_us_ = 0;
    uint64_t last_interaction_us_ = 0;
    uint64_t home_view_expire_us_ = 0;

    int last_rendered_second_ = -1;
    int last_rendered_minute_ = -1;
    bool last_rendered_valid_ = false;
    bool last_rendered_alarm_enabled_ = false;
    bool last_rendered_auto_light_ = false;
    bool dirty_ = true;
};

}  // namespace apps
