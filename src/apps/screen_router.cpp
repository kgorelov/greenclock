#include "apps/screen_router.hpp"

#include "domain/math_utils.hpp"

namespace apps {

ScreenRouter::ScreenRouter(ScreenContext ctx)
    : ctx_(ctx),
      clock_screen_(ctx_),
      alarm_screen_(ctx_),
      date_screen_(ctx_),
      temp_screen_(ctx_),
      temp_history_screen_(ctx_),
      settings_screen_(ctx_),
      screens_{&clock_screen_,
               &alarm_screen_,
               &date_screen_,
               &temp_screen_,
               &temp_history_screen_,
               &settings_screen_} {}

void ScreenRouter::on_enter() {
    active_idx_ = 0;
    active().on_enter(0);
    blink_.reset(0);
    last_interaction_us_ = 0;
    last_probe_us_ = 0;
    dirty_ = true;
}

void ScreenRouter::handle_event(const drivers::ButtonEvent& event) {
    if (event.type == drivers::ButtonEventType::Click ||
        event.type == drivers::ButtonEventType::LongPress ||
        event.type == drivers::ButtonEventType::Repeat) {
        last_interaction_us_ = event.timestamp_us;
        blink_.reset(event.timestamp_us);
    }

    ScreenAction action = active().handle_event(event);
    if (action == ScreenAction::Consumed) {
        dirty_ = true;
        return;
    }

    if (action == ScreenAction::None && !active().is_editing()) {
        if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::Click) {
            action = ScreenAction::CycleNextScreen;
        } else if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::Click) {
            action = ScreenAction::CyclePrevScreen;
        } else if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
            action = ScreenAction::JumpHome;
        }
    }

    switch (action) {
        case ScreenAction::CycleNextScreen:
            switch_to(static_cast<size_t>(domain::wrap_range(static_cast<int>(active_idx_) + 1, 0, 5)),
                      event.timestamp_us);
            ctx_.sound.play_ui_navigate(event.timestamp_us);
            break;
        case ScreenAction::CyclePrevScreen:
            switch_to(static_cast<size_t>(domain::wrap_range(static_cast<int>(active_idx_) - 1, 0, 5)),
                      event.timestamp_us);
            ctx_.sound.play_ui_navigate(event.timestamp_us);
            break;
        case ScreenAction::JumpHome:
            if (active_idx_ != 0) {
                ctx_.sound.play_ui_navigate(event.timestamp_us);
            }
            switch_to(0, event.timestamp_us);
            break;
        case ScreenAction::Consumed:
        case ScreenAction::None:
            break;
    }
}

void ScreenRouter::process(uint64_t now_us) {
    const bool ringing = ctx_.alarm.is_ringing();
    const bool snoozed = ctx_.alarm.is_snoozed();
    const uint64_t blink_period_us = ringing ? kAlarmFlashIntervalUs : kBlinkIntervalUs;

    if (active().is_editing()) {
        if ((now_us - last_interaction_us_) >= kEditIdleTimeoutUs) {
            active().cancel_edit();
            switch_to(0, now_us);
            return;
        }
    } else if (active_idx_ != 0 && (now_us - last_interaction_us_) >= kViewIdleTimeoutUs) {
        switch_to(0, now_us);
        return;
    }

    active().process(now_us);

    if (active().wants_blink() || ringing || snoozed) {
        if (blink_.update(now_us, blink_period_us)) {
            dirty_ = true;
        }
    }

    if (!dirty_ && (now_us - last_probe_us_) >= kFrameProbeIntervalUs) {
        last_probe_us_ = now_us;
        render_into_buffer(probe_frame_);
        if (probe_frame_ != last_frame_) {
            dirty_ = true;
        }
    }
}

void ScreenRouter::render(ui::Canvas& canvas) {
    dirty_ = false;
    render_into_buffer(last_frame_);
    canvas.blit(last_frame_.rows());
}

void ScreenRouter::switch_to(size_t next_idx, uint64_t now_us) {
    if (next_idx < screens_.size()) {
        if (next_idx != active_idx_) {
            active().on_exit();
            active_idx_ = next_idx;
            active().on_enter(now_us);
        } else {
            active().on_enter(now_us);
        }
    }
    dirty_ = true;
}

void ScreenRouter::render_into_buffer(ui::FrameBuffer& target) const {
    target.clear();
    ui::Canvas fb_canvas(target);
    active().render(fb_canvas, blink_.visible());

    if (ctx_.alarm.is_ringing() || ctx_.alarm.is_snoozed()) {
        fb_canvas.set_indicator(ui::StatusIndicator::Alarm, blink_.visible());
    }
    if (ctx_.alarm.is_ringing()) {
        fb_canvas.set_flash_leds(blink_.visible());
    }
}

}  // namespace apps
