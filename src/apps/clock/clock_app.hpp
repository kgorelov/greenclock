#pragma once

#include <cstdint>

#include "services/clock_service.hpp"
#include "ui/application.hpp"

namespace apps {

/**
 * Foreground clock application supporting live time/date/temperature views
 * and non-blocking button-driven time/date editing.
 */
class ClockApp final : public ui::IApplication {
public:
    explicit ClockApp(services::ClockService& clock_service);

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

    void enter_set_time(uint64_t now_us);
    void adjust_draft_field(int delta);
    void commit_set_time();

    services::ClockService& clock_service_;
    State state_ = State::Home;
    HomeView home_view_ = HomeView::Time;
    SetField set_field_ = SetField::Hour;

    drivers::DateTime draft_{};
    bool blink_visible_ = true;
    uint64_t last_blink_us_ = 0;
    uint64_t last_interaction_us_ = 0;
    uint64_t home_view_expire_us_ = 0;

    int last_rendered_second_ = -1;
    int last_rendered_minute_ = -1;
    bool last_rendered_valid_ = false;
    bool dirty_ = true;
};

}  // namespace apps
