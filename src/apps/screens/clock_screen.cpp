#include "apps/screens/clock_screen.hpp"

#include "domain/math_utils.hpp"
#include "ui/time_display.hpp"

namespace apps {

ClockScreen::ClockScreen(ScreenContext& ctx) : ctx_(ctx), sequence_(ctx) {}

void ClockScreen::on_enter(uint64_t) {
    editor_.stop();
}

ScreenAction ClockScreen::handle_event(const drivers::ButtonEvent& event) {
    if (editor_.active()) {
        editor_.handle_event(event, ctx_.sound);
        return ScreenAction::Consumed;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        sequence_.load_from_clock();
        editor_.start(sequence_);
        ctx_.sound.play_ui_tick(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::None;
}

void ClockScreen::render(ui::Canvas& canvas, bool blink_visible) const {
    if (editor_.active()) {
        editor_.render(canvas, blink_visible);
        return;
    }

    drivers::DateTime dt{};
    const bool valid = ctx_.clock.get_time(dt);
    canvas.set_indicator(ui::StatusIndicator::Alarm, ctx_.alarm.any_enabled());
    canvas.set_indicator(ui::StatusIndicator::HourlyChime, ctx_.config.hourly_chime_enabled);
    canvas.set_indicator(ui::StatusIndicator::AutoLight,
                         ctx_.brightness.mode() == services::BrightnessMode::Auto);

    if (!valid) {
        canvas.text(0, 0, "--:--");
        return;
    }

    canvas.set_weekday(dt.weekday, true);
    ui::draw_hhmm(canvas, dt.hour, dt.minute, ctx_.config.time_format, (dt.second % 2) == 0);
}

void ClockScreen::TimeEditSequence::load_from_clock() {
    if (!ctx_.clock.get_time(draft_)) {
        draft_ = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
}

void ClockScreen::TimeEditSequence::adjust_field(uint8_t field_idx, int delta, uint64_t now_us) {
    if (field_idx == 0) {
        draft_.hour = domain::wrap_range(draft_.hour + delta, 0, 23);
    } else {
        draft_.minute = domain::wrap_range(draft_.minute + delta, 0, 59);
    }
    ctx_.sound.play_ui_tick(now_us);
}

void ClockScreen::TimeEditSequence::render_field(ui::Canvas& canvas,
                                                 uint8_t field_idx,
                                                 bool blink_visible) const {
    canvas.set_weekday(draft_.weekday, true);
    const bool show_hr = (field_idx != 0 || blink_visible);
    const bool show_min = (field_idx != 1 || blink_visible);
    ui::draw_hhmm(canvas, draft_.hour, draft_.minute, ctx_.config.time_format, true, show_hr, show_min);
}

void ClockScreen::TimeEditSequence::commit() {
    drivers::DateTime latest{};
    if (ctx_.clock.get_time(latest)) {
        latest.hour = draft_.hour;
        latest.minute = draft_.minute;
        latest.second = 0;
        ctx_.clock.set_time(latest);
        return;
    }
    draft_.second = 0;
    ctx_.clock.set_time(draft_);
}

}  // namespace apps
