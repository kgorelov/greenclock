#include "apps/screens/alarm_screen.hpp"

#include "domain/math_utils.hpp"
#include "domain/time_types.hpp"
#include "ui/time_display.hpp"

namespace apps {

AlarmScreen::AlarmScreen(ScreenContext& ctx) : ctx_(ctx), sequence_(ctx) {}

void AlarmScreen::on_enter(uint64_t) {
    editor_.stop();
}

ScreenAction AlarmScreen::handle_event(const drivers::ButtonEvent& event) {
    if (editor_.active()) {
        editor_.handle_event(event, ctx_.sound);
        return ScreenAction::Consumed;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        sequence_.load_from_alarm();
        editor_.start(sequence_);
        ctx_.sound.play_ui_tick(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::None;
}

void AlarmScreen::render(ui::Canvas& canvas, bool blink_visible) const {
    if (editor_.active()) {
        editor_.render(canvas, blink_visible);
        return;
    }

    const domain::Alarm& alarm = ctx_.alarm.get_alarm(0);
    canvas.set_indicator(ui::StatusIndicator::Alarm, alarm.enabled);
    ui::draw_weekday_mask(canvas, alarm.weekday_mask);
    if (!alarm.enabled) {
        canvas.text(0, 0, "AL:OF");
        return;
    }
    ui::draw_hhmm(canvas, alarm.hour, alarm.minute, ctx_.config.time_format, true);
}

void AlarmScreen::AlarmEditSequence::load_from_alarm() {
    draft_ = ctx_.alarm.get_alarm(0);
}

void AlarmScreen::AlarmEditSequence::adjust_field(uint8_t field_idx, int delta, uint64_t now_us) {
    switch (field_idx) {
        case 0:
            draft_.enabled = !draft_.enabled;
            break;
        case 1:
            draft_.hour = static_cast<uint8_t>(domain::wrap_range(static_cast<int>(draft_.hour) + delta, 0, 23));
            break;
        case 2:
            draft_.minute = static_cast<uint8_t>(domain::wrap_range(static_cast<int>(draft_.minute) + delta, 0, 59));
            break;
        case 3:
            draft_.weekday_mask = domain::weekday_mask::cycle_preset(draft_.weekday_mask, delta);
            break;
        default:
            break;
    }
    ctx_.sound.play_ui_tick(now_us);
}

void AlarmScreen::AlarmEditSequence::render_field(ui::Canvas& canvas,
                                                  uint8_t field_idx,
                                                  bool blink_visible) const {
    canvas.set_indicator(ui::StatusIndicator::Alarm, draft_.enabled);
    ui::draw_weekday_mask(canvas, draft_.weekday_mask);

    if (field_idx == 0) {
        canvas.text(0, 0, "AL");
        canvas.glyph(10, 0, ':');
        if (blink_visible) {
            canvas.text(13, 0, draft_.enabled ? "ON" : "OF");
        }
        return;
    }

    if (field_idx == 1 || field_idx == 2) {
        const bool show_hr = (field_idx != 1 || blink_visible);
        const bool show_min = (field_idx != 2 || blink_visible);
        ui::draw_hhmm(canvas, draft_.hour, draft_.minute, ctx_.config.time_format, true, show_hr, show_min);
        return;
    }

    if (blink_visible) {
        canvas.text(3, 0, domain::weekday_mask::preset_short_label(draft_.weekday_mask));
    }
}

void AlarmScreen::AlarmEditSequence::commit() {
    ctx_.config.alarm0 = draft_;
    ctx_.settings.save_and_apply(true);
}

}  // namespace apps
