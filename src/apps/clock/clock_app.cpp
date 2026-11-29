#include "apps/clock/clock_app.hpp"

#include <cmath>
#include <cstdio>

#include "drivers/ds3231_codec.hpp"

namespace apps {

namespace {

constexpr uint64_t kSecondaryViewDurationUs = 3'000'000;
constexpr uint64_t kBlinkIntervalUs = 400'000;
constexpr uint64_t kSetTimeoutUs = 15'000'000;

int wrap_range(int value, int min_val, int max_val) {
    const int span = max_val - min_val + 1;
    int offset = (value - min_val) % span;
    if (offset < 0) {
        offset += span;
    }
    return min_val + offset;
}

}  // namespace

ClockApp::ClockApp(services::ClockService& clock_service) : clock_service_(clock_service) {}

void ClockApp::on_enter() {
    state_ = State::Home;
    home_view_ = HomeView::Time;
    last_rendered_second_ = -1;
    last_rendered_minute_ = -1;
    last_rendered_valid_ = false;
    dirty_ = true;
}

void ClockApp::on_exit() {}

void ClockApp::handle_event(const drivers::ButtonEvent& event) {
    if (state_ == State::Home) {
        if (event.button == drivers::Button::Set && event.type == drivers::ButtonEventType::Click) {
            enter_set_time(event.timestamp_us);
        } else if (event.button == drivers::Button::Up && event.type == drivers::ButtonEventType::Click) {
            if (home_view_ == HomeView::Time) {
                home_view_ = HomeView::Date;
            } else if (home_view_ == HomeView::Date) {
                home_view_ = HomeView::Temperature;
            } else {
                home_view_ = HomeView::Time;
            }
            home_view_expire_us_ = event.timestamp_us + kSecondaryViewDurationUs;
            dirty_ = true;
        } else if (event.button == drivers::Button::Down && event.type == drivers::ButtonEventType::Click) {
            if (home_view_ != HomeView::Time) {
                home_view_ = HomeView::Time;
                dirty_ = true;
            }
        }
        return;
    }

    // State::SetTime
    if (event.type == drivers::ButtonEventType::Click ||
        event.type == drivers::ButtonEventType::LongPress ||
        event.type == drivers::ButtonEventType::Repeat) {
        last_interaction_us_ = event.timestamp_us;
        blink_visible_ = true;
        last_blink_us_ = event.timestamp_us;
    }

    if (event.button == drivers::Button::Down && event.type == drivers::ButtonEventType::LongPress) {
        state_ = State::Home;
        home_view_ = HomeView::Time;
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Set && event.type == drivers::ButtonEventType::LongPress) {
        commit_set_time();
        state_ = State::Home;
        home_view_ = HomeView::Time;
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Set && event.type == drivers::ButtonEventType::Click) {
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

    if (event.button == drivers::Button::Up &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_draft_field(+1);
        dirty_ = true;
    } else if (event.button == drivers::Button::Down &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_draft_field(-1);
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
        if (valid != last_rendered_valid_ ||
            (valid && (dt.second != last_rendered_second_ || dt.minute != last_rendered_minute_))) {
            dirty_ = true;
        }
        return;
    }

    // State::SetTime
    if ((now_us - last_interaction_us_) >= kSetTimeoutUs) {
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
        last_rendered_valid_ = valid;
        last_rendered_second_ = valid ? dt.second : -1;
        last_rendered_minute_ = valid ? dt.minute : -1;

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

        // HomeView::Time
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

    // State::SetTime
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

void ClockApp::commit_set_time() {
    draft_.second = 0;
    draft_.weekday = drivers::compute_weekday(draft_.year, draft_.month, draft_.day);
    clock_service_.set_time(draft_);
}

}  // namespace apps
