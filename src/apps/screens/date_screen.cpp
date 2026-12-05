#include "apps/screens/date_screen.hpp"

#include "domain/math_utils.hpp"

namespace apps {

DateScreen::DateScreen(ScreenContext& ctx) : ctx_(ctx), sequence_(ctx) {}

void DateScreen::on_enter(uint64_t) {
    editor_.stop();
}

ScreenAction DateScreen::handle_event(const drivers::ButtonEvent& event) {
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

void DateScreen::render(ui::Canvas& canvas, bool blink_visible) const {
    if (editor_.active()) {
        editor_.render(canvas, blink_visible);
        return;
    }

    drivers::DateTime dt{};
    if (!ctx_.clock.get_time(dt)) {
        canvas.text(0, 0, "--");
        canvas.glyph(10, 0, '-');
        canvas.text(13, 0, "--");
        return;
    }
    canvas.set_weekday(dt.weekday, true);
    canvas.number(0, 0, dt.month, 2);
    canvas.glyph(10, 0, '-');
    canvas.number(13, 0, dt.day, 2);
}

void DateScreen::DateEditSequence::load_from_clock() {
    if (!ctx_.clock.get_time(draft_)) {
        draft_ = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
}

void DateScreen::DateEditSequence::adjust_field(uint8_t field_idx, int delta, uint64_t now_us) {
    if (field_idx == 0) {
        draft_.year = domain::wrap_range(draft_.year + delta, 2000, 2099);
    } else if (field_idx == 1) {
        draft_.month = domain::wrap_range(draft_.month + delta, 1, 12);
    } else {
        const int max_day = drivers::days_in_month(draft_.year, draft_.month);
        draft_.day = domain::wrap_range(draft_.day + delta, 1, max_day);
    }
    const int max_day = drivers::days_in_month(draft_.year, draft_.month);
    if (draft_.day > max_day) {
        draft_.day = max_day;
    }
    draft_.weekday = drivers::compute_weekday(draft_.year, draft_.month, draft_.day);
    ctx_.sound.play_ui_tick(now_us);
}

void DateScreen::DateEditSequence::render_field(ui::Canvas& canvas,
                                                uint8_t field_idx,
                                                bool blink_visible) const {
    canvas.set_weekday(draft_.weekday, true);
    if (field_idx == 0) {
        canvas.number(1, 0, 20, 2);
        if (blink_visible) {
            canvas.number(11, 0, draft_.year - 2000, 2);
        }
        return;
    }

    if (field_idx != 1 || blink_visible) {
        canvas.number(0, 0, draft_.month, 2);
    }
    canvas.glyph(10, 0, '-');
    if (field_idx != 2 || blink_visible) {
        canvas.number(13, 0, draft_.day, 2);
    }
}

void DateScreen::DateEditSequence::commit() {
    drivers::DateTime latest{};
    if (ctx_.clock.get_time(latest)) {
        latest.year = draft_.year;
        latest.month = draft_.month;
        latest.day = draft_.day;
        latest.weekday = drivers::compute_weekday(latest.year, latest.month, latest.day);
        ctx_.clock.set_time(latest);
        return;
    }
    draft_.weekday = drivers::compute_weekday(draft_.year, draft_.month, draft_.day);
    ctx_.clock.set_time(draft_);
}

}  // namespace apps
