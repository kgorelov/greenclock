#include "apps/clock/clock_app.hpp"

#include <array>
#include <cmath>
#include <cstdio>

#include "drivers/ds3231_codec.hpp"

namespace apps {

namespace {

constexpr uint64_t kSecondaryViewDurationUs = 3'000'000;
constexpr uint64_t kBlinkIntervalUs = 400'000;
constexpr uint64_t kSetTimeoutUs = 15'000'000;

constexpr uint8_t kMaskAllDays = 0x7F;
constexpr uint8_t kMaskWeekdays = 0x1F;
constexpr uint8_t kMaskWeekends = 0x60;

constexpr std::array<uint8_t, 5> kBrightnessPresets = {24, 64, 112, 176, 255};

int wrap_range(int value, int min_val, int max_val) {
    const int span = max_val - min_val + 1;
    int offset = (value - min_val) % span;
    if (offset < 0) {
        offset += span;
    }
    return min_val + offset;
}

int nearest_brightness_step(uint8_t level) {
    int best_idx = 0;
    int best_dist = 256;
    for (int i = 0; i < static_cast<int>(kBrightnessPresets.size()); ++i) {
        const int d = std::abs(static_cast<int>(level) - static_cast<int>(kBrightnessPresets[static_cast<size_t>(i)]));
        if (d < best_dist) {
            best_dist = d;
            best_idx = i;
        }
    }
    return best_idx + 1;
}

uint8_t cycle_day_preset(uint8_t current, int delta) {
    int idx = 0;
    if (current == kMaskWeekdays) {
        idx = 1;
    } else if (current == kMaskWeekends) {
        idx = 2;
    }
    idx = wrap_range(idx + delta, 0, 2);
    if (idx == 1) {
        return kMaskWeekdays;
    }
    if (idx == 2) {
        return kMaskWeekends;
    }
    return kMaskAllDays;
}

void render_weekday_mask(ui::Canvas& canvas, uint8_t mask) {
    for (int d = 1; d <= 7; ++d) {
        if ((mask & (1u << static_cast<unsigned>(d - 1))) != 0) {
            canvas.set_weekday(d, true);
        }
    }
}

}  // namespace

ClockApp::ClockApp(services::ClockService& clock_service,
                   services::AlarmService& alarm_service,
                   services::BrightnessService& brightness_service,
                   services::ConfigService& config_service)
    : clock_service_(clock_service),
      alarm_service_(alarm_service),
      brightness_service_(brightness_service),
      config_service_(config_service) {}

void ClockApp::on_enter() {
    state_ = State::Home;
    home_view_ = HomeView::Time;
    last_rendered_second_ = -1;
    last_rendered_minute_ = -1;
    last_rendered_valid_ = false;
    last_rendered_alarm_enabled_ = false;
    last_rendered_auto_light_ = false;
    dirty_ = true;
}

void ClockApp::on_exit() {}

void ClockApp::handle_event(const drivers::ButtonEvent& event) {
    if (state_ == State::Home) {
        if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
            enter_set_time(event.timestamp_us);
        } else if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
            enter_set_alarm(event.timestamp_us);
        } else if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::LongPress) {
            enter_set_brightness(event.timestamp_us);
        } else if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::Click) {
            if (home_view_ == HomeView::Time) {
                home_view_ = HomeView::Date;
            } else if (home_view_ == HomeView::Date) {
                home_view_ = HomeView::Temperature;
            } else {
                home_view_ = HomeView::Time;
            }
            home_view_expire_us_ = event.timestamp_us + kSecondaryViewDurationUs;
            dirty_ = true;
        } else if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::Click) {
            if (home_view_ != HomeView::Time) {
                home_view_ = HomeView::Time;
                dirty_ = true;
            }
        }
        return;
    }

    if (event.type == drivers::ButtonEventType::Click ||
        event.type == drivers::ButtonEventType::LongPress ||
        event.type == drivers::ButtonEventType::Repeat) {
        last_interaction_us_ = event.timestamp_us;
        blink_visible_ = true;
        last_blink_us_ = event.timestamp_us;
    }

    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        if (state_ == State::SetBrightness) {
            cancel_set_brightness();
        }
        state_ = State::Home;
        home_view_ = HomeView::Time;
        dirty_ = true;
        return;
    }

    if (state_ == State::SetTime) {
        if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
            commit_set_time();
            state_ = State::Home;
            home_view_ = HomeView::Time;
            dirty_ = true;
            return;
        }

        if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
            switch (set_field_) {
                case SetField::Hour:
                    set_field_ = SetField::Minute;
                    break;
                case SetField::Minute:
                    set_field_ = SetField::Year;
                    break;
                case SetField::Year:
                    set_field_ = SetField::Month;
                    break;
                case SetField::Month:
                    set_field_ = SetField::Day;
                    break;
                case SetField::Day:
                    commit_set_time();
                    state_ = State::Home;
                    home_view_ = HomeView::Time;
                    break;
            }
            dirty_ = true;
            return;
        }

        if (event.button == drivers::Button::Next &&
            (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
            adjust_draft_field(+1);
            dirty_ = true;
        } else if (event.button == drivers::Button::Back &&
                   (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
            adjust_draft_field(-1);
            dirty_ = true;
        }
        return;
    }

    if (state_ == State::SetAlarm) {
        if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
            commit_set_alarm();
            state_ = State::Home;
            home_view_ = HomeView::Time;
            dirty_ = true;
            return;
        }

        if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
            switch (alarm_field_) {
                case AlarmField::Enabled:
                    if (!draft_alarm_.enabled) {
                        commit_set_alarm();
                        state_ = State::Home;
                        home_view_ = HomeView::Time;
                    } else {
                        alarm_field_ = AlarmField::Hour;
                    }
                    break;
                case AlarmField::Hour:
                    alarm_field_ = AlarmField::Minute;
                    break;
                case AlarmField::Minute:
                    alarm_field_ = AlarmField::Days;
                    break;
                case AlarmField::Days:
                    commit_set_alarm();
                    state_ = State::Home;
                    home_view_ = HomeView::Time;
                    break;
            }
            dirty_ = true;
            return;
        }

        if (event.button == drivers::Button::Next &&
            (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
            adjust_alarm_field(+1);
            dirty_ = true;
        } else if (event.button == drivers::Button::Back &&
                   (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
            adjust_alarm_field(-1);
            dirty_ = true;
        }
        return;
    }

    // State::SetBrightness
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        commit_set_brightness();
        state_ = State::Home;
        home_view_ = HomeView::Time;
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        if (brightness_field_ == BrightnessField::Mode) {
            if (brightness_service_.mode() == services::BrightnessMode::Auto) {
                commit_set_brightness();
                state_ = State::Home;
                home_view_ = HomeView::Time;
            } else {
                brightness_field_ = BrightnessField::Level;
            }
        } else {
            commit_set_brightness();
            state_ = State::Home;
            home_view_ = HomeView::Time;
        }
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Next &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_brightness_field(+1);
        dirty_ = true;
    } else if (event.button == drivers::Button::Back &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_brightness_field(-1);
        dirty_ = true;
    }
}

void ClockApp::process(uint64_t now_us) {
    if (state_ == State::Home) {
        if (home_view_ != HomeView::Time && now_us >= home_view_expire_us_) {
            home_view_ = HomeView::Time;
            dirty_ = true;
        }

        drivers::DateTime dt{};
        const bool valid = clock_service_.get_time(dt);
        const bool alarm_en = alarm_service_.any_enabled();
        const bool auto_light = (brightness_service_.mode() == services::BrightnessMode::Auto);
        if (valid != last_rendered_valid_ ||
            alarm_en != last_rendered_alarm_enabled_ ||
            auto_light != last_rendered_auto_light_ ||
            (valid && (dt.second != last_rendered_second_ || dt.minute != last_rendered_minute_))) {
            dirty_ = true;
        }
        return;
    }

    if ((now_us - last_interaction_us_) >= kSetTimeoutUs) {
        if (state_ == State::SetBrightness) {
            cancel_set_brightness();
        }
        state_ = State::Home;
        home_view_ = HomeView::Time;
        dirty_ = true;
        return;
    }

    if ((now_us - last_blink_us_) >= kBlinkIntervalUs) {
        last_blink_us_ = now_us;
        blink_visible_ = !blink_visible_;
        dirty_ = true;
    }
}

void ClockApp::render(ui::Canvas& canvas) {
    dirty_ = false;
    canvas.clear();

    if (state_ == State::Home) {
        drivers::DateTime dt{};
        const bool valid = clock_service_.get_time(dt);
        const bool alarm_en = alarm_service_.any_enabled();
        const bool auto_light = (brightness_service_.mode() == services::BrightnessMode::Auto);

        last_rendered_valid_ = valid;
        last_rendered_second_ = valid ? dt.second : -1;
        last_rendered_minute_ = valid ? dt.minute : -1;
        last_rendered_alarm_enabled_ = alarm_en;
        last_rendered_auto_light_ = auto_light;

        canvas.set_indicator(ui::StatusIndicator::Alarm, alarm_en);
        canvas.set_indicator(ui::StatusIndicator::AutoLight, auto_light);

        if (valid) {
            canvas.set_weekday(dt.weekday, true);
        }

        if (home_view_ == HomeView::Date) {
            if (valid) {
                canvas.number(0, 0, dt.month, 2);
                canvas.glyph(10, 0, '-');
                canvas.number(13, 0, dt.day, 2);
            } else {
                canvas.text(0, 0, "--");
                canvas.glyph(10, 0, '-');
                canvas.text(13, 0, "--");
            }
            return;
        }

        if (home_view_ == HomeView::Temperature) {
            canvas.set_indicator(ui::StatusIndicator::Celsius, true);
            float temp_c = 0.0f;
            if (clock_service_.get_temperature_c(temp_c)) {
                const int whole = static_cast<int>(std::round(temp_c));
                char buf[8]{};
                std::snprintf(buf, sizeof(buf), "%2dC", whole);
                canvas.text(4, 0, buf);
            } else {
                canvas.text(4, 0, "--C");
            }
            return;
        }

        if (!valid) {
            canvas.text(0, 0, "--:--");
            return;
        }
        canvas.number(0, 0, dt.hour, 2);
        if ((dt.second % 2) == 0) {
            canvas.glyph(10, 0, ':');
        }
        canvas.number(13, 0, dt.minute, 2);
        return;
    }

    if (state_ == State::SetTime) {
        canvas.set_weekday(draft_.weekday, true);

        if (set_field_ == SetField::Hour || set_field_ == SetField::Minute) {
            if (set_field_ != SetField::Hour || blink_visible_) {
                canvas.number(0, 0, draft_.hour, 2);
            }
            canvas.glyph(10, 0, ':');
            if (set_field_ != SetField::Minute || blink_visible_) {
                canvas.number(13, 0, draft_.minute, 2);
            }
        } else if (set_field_ == SetField::Year) {
            canvas.number(1, 0, 20, 2);
            if (blink_visible_) {
                canvas.number(11, 0, draft_.year - 2000, 2);
            }
        } else {
            if (set_field_ != SetField::Month || blink_visible_) {
                canvas.number(0, 0, draft_.month, 2);
            }
            canvas.glyph(10, 0, '-');
            if (set_field_ != SetField::Day || blink_visible_) {
                canvas.number(13, 0, draft_.day, 2);
            }
        }
        return;
    }

    if (state_ == State::SetAlarm) {
        canvas.set_indicator(ui::StatusIndicator::Alarm, draft_alarm_.enabled);
        render_weekday_mask(canvas, draft_alarm_.weekday_mask);

        if (alarm_field_ == AlarmField::Enabled) {
            canvas.text(0, 0, "AL");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.text(13, 0, draft_alarm_.enabled ? "ON" : "OF");
            }
        } else if (alarm_field_ == AlarmField::Hour || alarm_field_ == AlarmField::Minute) {
            if (alarm_field_ != AlarmField::Hour || blink_visible_) {
                canvas.number(0, 0, draft_alarm_.hour, 2);
            }
            canvas.glyph(10, 0, ':');
            if (alarm_field_ != AlarmField::Minute || blink_visible_) {
                canvas.number(13, 0, draft_alarm_.minute, 2);
            }
        } else {
            if (blink_visible_) {
                if (draft_alarm_.weekday_mask == kMaskWeekdays) {
                    canvas.text(3, 0, "M-F");
                } else if (draft_alarm_.weekday_mask == kMaskWeekends) {
                    canvas.text(3, 0, "S-S");
                } else {
                    canvas.text(3, 0, "ALL");
                }
            }
        }
        return;
    }

    // State::SetBrightness
    const bool is_auto = (brightness_service_.mode() == services::BrightnessMode::Auto);
    canvas.set_indicator(ui::StatusIndicator::AutoLight, is_auto);
    canvas.text(0, 0, "BR");
    canvas.glyph(10, 0, ':');

    if (brightness_field_ == BrightnessField::Mode) {
        if (blink_visible_) {
            canvas.text(13, 0, is_auto ? "AU" : "MN");
        }
    } else {
        if (blink_visible_) {
            canvas.number(15, 0, draft_brightness_step_, 1);
        }
    }
}

void ClockApp::enter_set_time(uint64_t now_us) {
    if (!clock_service_.get_time(draft_)) {
        draft_ = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
    state_ = State::SetTime;
    set_field_ = SetField::Hour;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_set_alarm(uint64_t now_us) {
    draft_alarm_ = alarm_service_.get_alarm(0);
    state_ = State::SetAlarm;
    alarm_field_ = AlarmField::Enabled;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_set_brightness(uint64_t now_us) {
    saved_brightness_mode_ = brightness_service_.mode();
    saved_manual_brightness_ = brightness_service_.manual_level();
    draft_brightness_step_ = nearest_brightness_step(saved_manual_brightness_);

    state_ = State::SetBrightness;
    brightness_field_ = BrightnessField::Mode;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::adjust_draft_field(int delta) {
    switch (set_field_) {
        case SetField::Hour:
            draft_.hour = wrap_range(draft_.hour + delta, 0, 23);
            break;
        case SetField::Minute:
            draft_.minute = wrap_range(draft_.minute + delta, 0, 59);
            break;
        case SetField::Year:
            draft_.year = wrap_range(draft_.year + delta, 2000, 2099);
            break;
        case SetField::Month:
            draft_.month = wrap_range(draft_.month + delta, 1, 12);
            break;
        case SetField::Day: {
            const int max_day = drivers::days_in_month(draft_.year, draft_.month);
            draft_.day = wrap_range(draft_.day + delta, 1, max_day);
            break;
        }
    }
    const int max_day = drivers::days_in_month(draft_.year, draft_.month);
    if (draft_.day > max_day) {
        draft_.day = max_day;
    }
    draft_.weekday = drivers::compute_weekday(draft_.year, draft_.month, draft_.day);
}

void ClockApp::adjust_alarm_field(int delta) {
    switch (alarm_field_) {
        case AlarmField::Enabled:
            draft_alarm_.enabled = !draft_alarm_.enabled;
            break;
        case AlarmField::Hour:
            draft_alarm_.hour = static_cast<uint8_t>(wrap_range(static_cast<int>(draft_alarm_.hour) + delta, 0, 23));
            break;
        case AlarmField::Minute:
            draft_alarm_.minute = static_cast<uint8_t>(wrap_range(static_cast<int>(draft_alarm_.minute) + delta, 0, 59));
            break;
        case AlarmField::Days:
            draft_alarm_.weekday_mask = cycle_day_preset(draft_alarm_.weekday_mask, delta);
            break;
    }
}

void ClockApp::adjust_brightness_field(int delta) {
    if (brightness_field_ == BrightnessField::Mode) {
        const auto next = (brightness_service_.mode() == services::BrightnessMode::Auto)
                              ? services::BrightnessMode::Manual
                              : services::BrightnessMode::Auto;
        brightness_service_.set_mode(next);
        return;
    }

    draft_brightness_step_ = wrap_range(draft_brightness_step_ + delta, 1, static_cast<int>(kBrightnessPresets.size()));
    brightness_service_.set_manual_level(kBrightnessPresets[static_cast<size_t>(draft_brightness_step_ - 1)]);
}

void ClockApp::commit_set_time() {
    draft_.second = 0;
    draft_.weekday = drivers::compute_weekday(draft_.year, draft_.month, draft_.day);
    clock_service_.set_time(draft_);
}

void ClockApp::commit_set_alarm() {
    alarm_service_.set_alarm(0, draft_alarm_);
    persist_current_config();
}

void ClockApp::commit_set_brightness() {
    persist_current_config();
}

void ClockApp::cancel_set_brightness() {
    brightness_service_.set_mode(saved_brightness_mode_);
    brightness_service_.set_manual_level(saved_manual_brightness_);
}

void ClockApp::persist_current_config() {
    services::AppConfig cfg{};
    cfg.brightness_mode = brightness_service_.mode();
    cfg.brightness_percent = services::level_to_brightness_percent(brightness_service_.manual_level());
    cfg.alarm0 = alarm_service_.get_alarm(0);
    config_service_.save_if_changed(cfg);
}

}  // namespace apps
