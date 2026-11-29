#pragma once

#include <cstdint>

#include "services/alarm_service.hpp"
#include "services/clock_service.hpp"
#include "ui/application.hpp"

namespace apps {

/**
 * Foreground clock application supporting live time/date/temperature views,
 * button-driven time/date editing, and alarm configuration.
 */
class ClockApp final : public ui::IApplication {
public:
    ClockApp(services::ClockService& clock_service, services::AlarmService& alarm_service);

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

    void enter_set_time(uint64_t now_us);
    void enter_set_alarm(uint64_t now_us);
    void adjust_draft_field(int delta);
    void adjust_alarm_field(int delta);
    void commit_set_time();
    void commit_set_alarm();

    services::ClockService& clock_service_;
    services::AlarmService& alarm_service_;

    State state_ = State::Home;
    HomeView home_view_ = HomeView::Time;
    SetField set_field_ = SetField::Hour;
    AlarmField alarm_field_ = AlarmField::Enabled;

    drivers::DateTime draft_{};
    services::Alarm draft_alarm_{};

    bool blink_visible_ = true;
    uint64_t last_blink_us_ = 0;
    uint64_t last_interaction_us_ = 0;
    uint64_t home_view_expire_us_ = 0;

    int last_rendered_second_ = -1;
    int last_rendered_minute_ = -1;
    bool last_rendered_valid_ = false;
    bool last_rendered_alarm_enabled_ = false;
    bool dirty_ = true;
};

}  // namespace apps
