#include "apps/clock/clock_app.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "board_pico_clock_green.hpp"
#include "drivers/ds3231_codec.hpp"

namespace apps {

namespace {

constexpr uint64_t kBlinkIntervalUs = 400'000;
constexpr uint64_t kAlarmFlashIntervalUs = 200'000;
constexpr uint64_t kViewIdleTimeoutUs = 30'000'000;
constexpr uint64_t kEditIdleTimeoutUs = 15'000'000;
constexpr uint64_t kHistoryValueDurationUs = 2'500'000;

constexpr uint8_t kScreenCount = 6;
constexpr uint8_t kSettingCount = 8;

constexpr uint8_t kMaskAllDays = 0x7F;
constexpr uint8_t kMaskWeekdays = 0x1F;
constexpr uint8_t kMaskWeekends = 0x60;

int wrap_range(int value, int min_val, int max_val) {
    const int span = max_val - min_val + 1;
    int offset = (value - min_val) % span;
    if (offset < 0) {
        offset += span;
    }
    return min_val + offset;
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
                   services::SoundService& sound_service,
                   services::NightModeService& night_mode_service,
                   services::TempHistoryService& temp_history_service,
                   services::ConfigService& config_service,
                   services::AppConfig& config)
    : clock_service_(clock_service),
      alarm_service_(alarm_service),
      brightness_service_(brightness_service),
      sound_service_(sound_service),
      night_mode_service_(night_mode_service),
      temp_history_service_(temp_history_service),
      config_service_(config_service),
      config_(config) {}

void ClockApp::on_enter() {
    screen_ = Screen::Clock;
    mode_ = Mode::View;
    history_show_value_ = false;
    last_rendered_second_ = -1;
    last_rendered_minute_ = -1;
    last_rendered_valid_ = false;
    dirty_ = true;
}

void ClockApp::on_exit() {}

void ClockApp::handle_event(const drivers::ButtonEvent& event) {
    if (event.type == drivers::ButtonEventType::Click ||
        event.type == drivers::ButtonEventType::LongPress ||
        event.type == drivers::ButtonEventType::Repeat) {
        last_interaction_us_ = event.timestamp_us;
        blink_visible_ = true;
        last_blink_us_ = event.timestamp_us;
    }

    switch (mode_) {
        case Mode::View:
            handle_view_event(event);
            break;
        case Mode::EditTime:
            handle_edit_time_event(event);
            break;
        case Mode::EditAlarm:
            handle_edit_alarm_event(event);
            break;
        case Mode::EditDate:
            handle_edit_date_event(event);
            break;
        case Mode::SettingsList:
            handle_settings_list_event(event);
            break;
        case Mode::EditSetting:
            handle_edit_setting_event(event);
            break;
    }
}

void ClockApp::handle_view_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::Click) {
        const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(screen_) + 1u) % kScreenCount);
        screen_ = static_cast<Screen>(next);
        history_show_value_ = false;
        sound_service_.play_ui_navigate(event.timestamp_us);
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::Click) {
        const uint8_t prev = static_cast<uint8_t>((static_cast<uint8_t>(screen_) + kScreenCount - 1u) % kScreenCount);
        screen_ = static_cast<Screen>(prev);
        history_show_value_ = false;
        sound_service_.play_ui_navigate(event.timestamp_us);
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        if (screen_ != Screen::Clock) {
            sound_service_.play_ui_navigate(event.timestamp_us);
        }
        screen_ = Screen::Clock;
        history_show_value_ = false;
        dirty_ = true;
        return;
    }

    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        switch (screen_) {
            case Screen::Clock:
                sound_service_.play_ui_tick(event.timestamp_us);
                enter_edit_time(event.timestamp_us);
                break;
            case Screen::Alarm:
                sound_service_.play_ui_tick(event.timestamp_us);
                enter_edit_alarm(event.timestamp_us);
                break;
            case Screen::Date:
                sound_service_.play_ui_tick(event.timestamp_us);
                enter_edit_date(event.timestamp_us);
                break;
            case Screen::Temperature:
                config_.temp_unit = (config_.temp_unit == services::TempUnit::Celsius)
                                        ? services::TempUnit::Fahrenheit
                                        : services::TempUnit::Celsius;
                config_service_.save_if_changed(config_);
                sound_service_.play_ui_confirm(event.timestamp_us);
                dirty_ = true;
                break;
            case Screen::TempHistory:
                history_show_value_ = !history_show_value_;
                history_value_expire_us_ = event.timestamp_us + kHistoryValueDurationUs;
                sound_service_.play_ui_tick(event.timestamp_us);
                dirty_ = true;
                break;
            case Screen::Settings:
                sound_service_.play_ui_tick(event.timestamp_us);
                enter_settings_list(event.timestamp_us);
                break;
        }
    }
}

void ClockApp::handle_edit_time_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        mode_ = Mode::View;
        sound_service_.play_ui_reject(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        commit_time();
        mode_ = Mode::View;
        sound_service_.play_ui_confirm(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        if (time_field_ == TimeField::Hour) {
            time_field_ = TimeField::Minute;
            sound_service_.play_ui_tick(event.timestamp_us);
        } else {
            commit_time();
            mode_ = Mode::View;
            sound_service_.play_ui_confirm(event.timestamp_us);
        }
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Next &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_time_field(+1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    } else if (event.button == drivers::Button::Back &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_time_field(-1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    }
}

void ClockApp::handle_edit_alarm_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        mode_ = Mode::View;
        sound_service_.play_ui_reject(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        commit_alarm();
        mode_ = Mode::View;
        sound_service_.play_ui_confirm(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        switch (alarm_field_) {
            case AlarmField::Enabled:
                if (!draft_alarm_.enabled) {
                    commit_alarm();
                    mode_ = Mode::View;
                    sound_service_.play_ui_confirm(event.timestamp_us);
                } else {
                    alarm_field_ = AlarmField::Hour;
                    sound_service_.play_ui_tick(event.timestamp_us);
                }
                break;
            case AlarmField::Hour:
                alarm_field_ = AlarmField::Minute;
                sound_service_.play_ui_tick(event.timestamp_us);
                break;
            case AlarmField::Minute:
                alarm_field_ = AlarmField::Days;
                sound_service_.play_ui_tick(event.timestamp_us);
                break;
            case AlarmField::Days:
                commit_alarm();
                mode_ = Mode::View;
                sound_service_.play_ui_confirm(event.timestamp_us);
                break;
        }
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Next &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_alarm_field(+1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    } else if (event.button == drivers::Button::Back &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_alarm_field(-1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    }
}

void ClockApp::handle_edit_date_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        mode_ = Mode::View;
        sound_service_.play_ui_reject(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        commit_date();
        mode_ = Mode::View;
        sound_service_.play_ui_confirm(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        if (date_field_ == DateField::Year) {
            date_field_ = DateField::Month;
            sound_service_.play_ui_tick(event.timestamp_us);
        } else if (date_field_ == DateField::Month) {
            date_field_ = DateField::Day;
            sound_service_.play_ui_tick(event.timestamp_us);
        } else {
            commit_date();
            mode_ = Mode::View;
            sound_service_.play_ui_confirm(event.timestamp_us);
        }
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Next &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_date_field(+1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    } else if (event.button == drivers::Button::Back &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_date_field(-1);
        sound_service_.play_ui_tick(event.timestamp_us);
        dirty_ = true;
    }
}

void ClockApp::handle_settings_list_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        mode_ = Mode::View;
        sound_service_.play_ui_navigate(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::Click) {
        const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(setting_item_) + 1u) % kSettingCount);
        setting_item_ = static_cast<SettingItem>(next);
        sound_service_.play_ui_navigate(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::Click) {
        const uint8_t prev =
            static_cast<uint8_t>((static_cast<uint8_t>(setting_item_) + kSettingCount - 1u) % kSettingCount);
        setting_item_ = static_cast<SettingItem>(prev);
        sound_service_.play_ui_navigate(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        sound_service_.play_ui_tick(event.timestamp_us);
        enter_edit_setting(event.timestamp_us);
    }
}

void ClockApp::handle_edit_setting_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        cancel_setting();
        mode_ = Mode::SettingsList;
        sound_service_.play_ui_reject(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        commit_setting();
        mode_ = Mode::SettingsList;
        sound_service_.play_ui_confirm(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        if (setting_item_ == SettingItem::NightMode && draft_cfg_.night_mode.enabled) {
            if (night_field_ == NightEditField::Enabled) {
                night_field_ = NightEditField::StartHour;
                sound_service_.play_ui_tick(event.timestamp_us);
                dirty_ = true;
                return;
            }
            if (night_field_ == NightEditField::StartHour) {
                night_field_ = NightEditField::StartMinute;
                sound_service_.play_ui_tick(event.timestamp_us);
                dirty_ = true;
                return;
            }
            if (night_field_ == NightEditField::StartMinute) {
                night_field_ = NightEditField::EndHour;
                sound_service_.play_ui_tick(event.timestamp_us);
                dirty_ = true;
                return;
            }
            if (night_field_ == NightEditField::EndHour) {
                night_field_ = NightEditField::EndMinute;
                sound_service_.play_ui_tick(event.timestamp_us);
                dirty_ = true;
                return;
            }
        }
        commit_setting();
        mode_ = Mode::SettingsList;
        sound_service_.play_ui_confirm(event.timestamp_us);
        dirty_ = true;
        return;
    }
    if (event.button == drivers::Button::Next &&
        (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_setting_value(+1, event.timestamp_us);
        dirty_ = true;
    } else if (event.button == drivers::Button::Back &&
               (event.type == drivers::ButtonEventType::Click || event.type == drivers::ButtonEventType::Repeat)) {
        adjust_setting_value(-1, event.timestamp_us);
        dirty_ = true;
    }
}

void ClockApp::process(uint64_t now_us) {
    const bool ringing = alarm_service_.is_ringing();
    const bool snoozed = alarm_service_.is_snoozed();
    const uint64_t blink_period_us = ringing ? kAlarmFlashIntervalUs : kBlinkIntervalUs;

    if (mode_ == Mode::View) {
        if (screen_ != Screen::Clock && (now_us - last_interaction_us_) >= kViewIdleTimeoutUs) {
            screen_ = Screen::Clock;
            history_show_value_ = false;
            dirty_ = true;
            return;
        }
        if (screen_ == Screen::TempHistory && history_show_value_ && now_us >= history_value_expire_us_) {
            history_show_value_ = false;
            dirty_ = true;
        }

        if ((ringing || snoozed) && (now_us - last_blink_us_) >= blink_period_us) {
            last_blink_us_ = now_us;
            blink_visible_ = !blink_visible_;
            dirty_ = true;
        }

        drivers::DateTime dt{};
        const bool valid = clock_service_.get_time(dt);
        const bool alarm_en = alarm_service_.any_enabled();
        const bool chime_en = config_.hourly_chime_enabled;
        const bool auto_light = (brightness_service_.mode() == services::BrightnessMode::Auto);

        if (valid != last_rendered_valid_ ||
            alarm_en != last_rendered_alarm_enabled_ ||
            ringing != last_rendered_alarm_ringing_ ||
            snoozed != last_rendered_alarm_snoozed_ ||
            ((ringing || snoozed) && blink_visible_ != last_rendered_blink_visible_) ||
            chime_en != last_rendered_chime_enabled_ ||
            auto_light != last_rendered_auto_light_ ||
            (valid && (dt.second != last_rendered_second_ || dt.minute != last_rendered_minute_))) {
            dirty_ = true;
        }
        return;
    }

    if ((now_us - last_interaction_us_) >= kEditIdleTimeoutUs) {
        if (mode_ == Mode::EditSetting) {
            cancel_setting();
        }
        screen_ = Screen::Clock;
        mode_ = Mode::View;
        dirty_ = true;
        return;
    }

    if ((mode_ != Mode::SettingsList || ringing || snoozed) &&
        (now_us - last_blink_us_) >= blink_period_us) {
        last_blink_us_ = now_us;
        blink_visible_ = !blink_visible_;
        dirty_ = true;
    } else if (ringing != last_rendered_alarm_ringing_ || snoozed != last_rendered_alarm_snoozed_) {
        dirty_ = true;
    }
}

void ClockApp::render(ui::Canvas& canvas) {
    dirty_ = false;
    canvas.clear();

    if (mode_ == Mode::EditTime) {
        render_edit_time(canvas);
    } else if (mode_ == Mode::EditAlarm) {
        render_edit_alarm(canvas);
    } else if (mode_ == Mode::EditDate) {
        render_edit_date(canvas);
    } else if (mode_ == Mode::SettingsList) {
        render_settings_list(canvas);
    } else if (mode_ == Mode::EditSetting) {
        render_edit_setting(canvas);
    } else {
        switch (screen_) {
            case Screen::Clock:
                render_clock_view(canvas);
                break;
            case Screen::Alarm:
                render_alarm_view(canvas);
                break;
            case Screen::Date:
                render_date_view(canvas);
                break;
            case Screen::Temperature:
                render_temperature_view(canvas);
                break;
            case Screen::TempHistory:
                render_temp_history_view(canvas);
                break;
            case Screen::Settings:
                render_settings_title(canvas);
                break;
        }
    }

    last_rendered_alarm_ringing_ = alarm_service_.is_ringing();
    last_rendered_alarm_snoozed_ = alarm_service_.is_snoozed();
    last_rendered_blink_visible_ = blink_visible_;

    if (last_rendered_alarm_ringing_ || last_rendered_alarm_snoozed_) {
        canvas.set_indicator(ui::StatusIndicator::Alarm, blink_visible_);
    }
    if (last_rendered_alarm_ringing_) {
        canvas.set_flash_leds(blink_visible_);
    }
}

void ClockApp::render_time_hhmm(ui::Canvas& canvas,
                                int hour,
                                int minute,
                                bool show_colon,
                                bool show_hour,
                                bool show_minute) const {
    int disp_hour = hour;
    if (config_.time_format == services::TimeFormat::Hour12) {
        const bool is_pm = (hour >= 12);
        canvas.set_indicator(ui::StatusIndicator::Am, !is_pm);
        canvas.set_indicator(ui::StatusIndicator::Pm, is_pm);
        disp_hour = hour % 12;
        if (disp_hour == 0) {
            disp_hour = 12;
        }
    }

    if (show_hour) {
        canvas.number(0, 0, disp_hour, 2);
    }
    if (show_colon) {
        canvas.glyph(10, 0, ':');
    }
    if (show_minute) {
        canvas.number(13, 0, minute, 2);
    }
}

void ClockApp::render_clock_view(ui::Canvas& canvas) {
    drivers::DateTime dt{};
    const bool valid = clock_service_.get_time(dt);
    const bool alarm_en = alarm_service_.any_enabled();
    const bool chime_en = config_.hourly_chime_enabled;
    const bool auto_light = (brightness_service_.mode() == services::BrightnessMode::Auto);

    last_rendered_valid_ = valid;
    last_rendered_second_ = valid ? dt.second : -1;
    last_rendered_minute_ = valid ? dt.minute : -1;
    last_rendered_alarm_enabled_ = alarm_en;
    last_rendered_chime_enabled_ = chime_en;
    last_rendered_auto_light_ = auto_light;

    canvas.set_indicator(ui::StatusIndicator::Alarm, alarm_en);
    canvas.set_indicator(ui::StatusIndicator::HourlyChime, chime_en);
    canvas.set_indicator(ui::StatusIndicator::AutoLight, auto_light);

    if (!valid) {
        canvas.text(0, 0, "--:--");
        return;
    }

    canvas.set_weekday(dt.weekday, true);
    render_time_hhmm(canvas, dt.hour, dt.minute, (dt.second % 2) == 0, true, true);
}

void ClockApp::render_alarm_view(ui::Canvas& canvas) {
    const services::Alarm& alarm = alarm_service_.get_alarm(0);
    canvas.set_indicator(ui::StatusIndicator::Alarm, alarm.enabled);
    render_weekday_mask(canvas, alarm.weekday_mask);
    if (!alarm.enabled) {
        canvas.text(0, 0, "AL:OF");
    } else {
        render_time_hhmm(canvas, alarm.hour, alarm.minute, true, true, true);
    }
}

void ClockApp::render_date_view(ui::Canvas& canvas) {
    drivers::DateTime dt{};
    if (!clock_service_.get_time(dt)) {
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

void ClockApp::render_temperature_view(ui::Canvas& canvas) {
    const bool is_f = (config_.temp_unit == services::TempUnit::Fahrenheit);
    canvas.set_indicator(is_f ? ui::StatusIndicator::Fahrenheit : ui::StatusIndicator::Celsius, true);

    float temp_c = 0.0f;
    if (!clock_service_.get_temperature_c(temp_c)) {
        canvas.text(3, 0, is_f ? "--F" : "--C");
        return;
    }

    const float val = is_f ? (temp_c * 9.0f / 5.0f + 32.0f) : temp_c;
    const int tenths = static_cast<int>(std::round(val * 10.0f));
    const int whole = tenths / 10;
    const int frac = std::abs(tenths % 10);

    char buf[10]{};
    if (!is_f && whole >= 0 && whole <= 99) {
        std::snprintf(buf, sizeof(buf), "%2d.%dC", whole, frac);
        canvas.text(0, 0, buf);
    } else {
        std::snprintf(buf, sizeof(buf), "%2d%c", static_cast<int>(std::round(val)), is_f ? 'F' : 'C');
        canvas.text(3, 0, buf);
    }
}

void ClockApp::render_temp_history_view(ui::Canvas& canvas) {
    std::array<float, services::TempHistoryService::kMaxBuckets> history{};
    const size_t count = temp_history_service_.get_history(history);
    if (count == 0) {
        canvas.text(0, 0, "NO H");
        return;
    }

    if (history_show_value_) {
        const bool is_f = (config_.temp_unit == services::TempUnit::Fahrenheit);
        canvas.set_indicator(is_f ? ui::StatusIndicator::Fahrenheit : ui::StatusIndicator::Celsius, true);
        const float latest_c = history[count - 1u];
        const float val = is_f ? (latest_c * 9.0f / 5.0f + 32.0f) : latest_c;
        char buf[10]{};
        std::snprintf(buf, sizeof(buf), "%2d%c", static_cast<int>(std::round(val)), is_f ? 'F' : 'C');
        canvas.text(3, 0, buf);
        return;
    }

    float min_c = history[0];
    float max_c = history[0];
    for (size_t i = 1; i < count; ++i) {
        min_c = std::min(min_c, history[i]);
        max_c = std::max(max_c, history[i]);
    }
    if ((max_c - min_c) < 2.0f) {
        const float mid = 0.5f * (min_c + max_c);
        min_c = mid - 1.0f;
        max_c = mid + 1.0f;
    }

    const int start_x = board::kTextViewportWidth - static_cast<int>(count);
    for (size_t i = 0; i < count; ++i) {
        const float norm = (history[i] - min_c) / (max_c - min_c);
        int height = 1 + static_cast<int>(std::round(norm * static_cast<float>(board::kTextViewportHeight - 1)));
        if (height < 1) {
            height = 1;
        } else if (height > board::kTextViewportHeight) {
            height = board::kTextViewportHeight;
        }
        const int x = start_x + static_cast<int>(i);
        const int y_top = board::kTextViewportHeight - height;
        canvas.vline_viewport(x, y_top, board::kTextViewportHeight - 1, true);
    }
}

void ClockApp::render_settings_title(ui::Canvas& canvas) {
    canvas.text(3, 0, "SET");
}

void ClockApp::render_edit_time(ui::Canvas& canvas) {
    canvas.set_weekday(draft_dt_.weekday, true);
    const bool show_hr = (time_field_ != TimeField::Hour || blink_visible_);
    const bool show_min = (time_field_ != TimeField::Minute || blink_visible_);
    render_time_hhmm(canvas, draft_dt_.hour, draft_dt_.minute, true, show_hr, show_min);
}

void ClockApp::render_edit_alarm(ui::Canvas& canvas) {
    canvas.set_indicator(ui::StatusIndicator::Alarm, draft_alarm_.enabled);
    render_weekday_mask(canvas, draft_alarm_.weekday_mask);

    if (alarm_field_ == AlarmField::Enabled) {
        canvas.text(0, 0, "AL");
        canvas.glyph(10, 0, ':');
        if (blink_visible_) {
            canvas.text(13, 0, draft_alarm_.enabled ? "ON" : "OF");
        }
    } else if (alarm_field_ == AlarmField::Hour || alarm_field_ == AlarmField::Minute) {
        const bool show_hr = (alarm_field_ != AlarmField::Hour || blink_visible_);
        const bool show_min = (alarm_field_ != AlarmField::Minute || blink_visible_);
        render_time_hhmm(canvas, draft_alarm_.hour, draft_alarm_.minute, true, show_hr, show_min);
    } else if (blink_visible_) {
        if (draft_alarm_.weekday_mask == kMaskWeekdays) {
            canvas.text(3, 0, "M-F");
        } else if (draft_alarm_.weekday_mask == kMaskWeekends) {
            canvas.text(3, 0, "S-S");
        } else {
            canvas.text(3, 0, "ALL");
        }
    }
}

void ClockApp::render_edit_date(ui::Canvas& canvas) {
    canvas.set_weekday(draft_dt_.weekday, true);
    if (date_field_ == DateField::Year) {
        canvas.number(1, 0, 20, 2);
        if (blink_visible_) {
            canvas.number(11, 0, draft_dt_.year - 2000, 2);
        }
    } else {
        if (date_field_ != DateField::Month || blink_visible_) {
            canvas.number(0, 0, draft_dt_.month, 2);
        }
        canvas.glyph(10, 0, '-');
        if (date_field_ != DateField::Day || blink_visible_) {
            canvas.number(13, 0, draft_dt_.day, 2);
        }
    }
}

void ClockApp::render_settings_list(ui::Canvas& canvas) {
    switch (setting_item_) {
        case SettingItem::ButtonSounds:
            canvas.text(0, 0, config_.button_sound_enabled ? "BP:ON" : "BP:OF");
            break;
        case SettingItem::HourlyBell:
            canvas.set_indicator(ui::StatusIndicator::HourlyChime, config_.hourly_chime_enabled);
            canvas.text(0, 0, config_.hourly_chime_enabled ? "HB:ON" : "HB:OF");
            break;
        case SettingItem::Brightness:
            canvas.set_indicator(ui::StatusIndicator::AutoLight,
                                 config_.brightness_mode == services::BrightnessMode::Auto);
            if (config_.brightness_mode == services::BrightnessMode::Auto) {
                canvas.text(0, 0, "B:AU");
            } else {
                char buf[10]{};
                std::snprintf(buf, sizeof(buf), "B:%u", config_.brightness_percent);
                canvas.text(0, 0, buf);
            }
            break;
        case SettingItem::NightMode:
            canvas.text(0, 0, config_.night_mode.enabled ? "NM:ON" : "NM:OF");
            break;
        case SettingItem::TempUnit:
            canvas.text(0, 0, config_.temp_unit == services::TempUnit::Fahrenheit ? "TP: F" : "TP: C");
            break;
        case SettingItem::AlarmVolume: {
            char buf[10]{};
            std::snprintf(buf, sizeof(buf), "V%3u", config_.alarm_volume_percent);
            canvas.text(1, 0, buf);
            break;
        }
        case SettingItem::AlarmSound: {
            char buf[10]{};
            std::snprintf(buf, sizeof(buf), "SD: %u", static_cast<unsigned>(config_.alarm_melody_index + 1u));
            canvas.text(0, 0, buf);
            break;
        }
        case SettingItem::TimeFormat:
            canvas.text(0, 0, config_.time_format == services::TimeFormat::Hour12 ? "TF:12" : "TF:24");
            break;
    }
}

void ClockApp::render_edit_setting(ui::Canvas& canvas) {
    switch (setting_item_) {
        case SettingItem::ButtonSounds:
            canvas.text(0, 0, "BP");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.text(13, 0, draft_cfg_.button_sound_enabled ? "ON" : "OF");
            }
            break;
        case SettingItem::HourlyBell:
            canvas.set_indicator(ui::StatusIndicator::HourlyChime, draft_cfg_.hourly_chime_enabled);
            canvas.text(0, 0, "HB");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.text(13, 0, draft_cfg_.hourly_chime_enabled ? "ON" : "OF");
            }
            break;
        case SettingItem::Brightness:
            canvas.set_indicator(ui::StatusIndicator::AutoLight, draft_brightness_is_auto_);
            canvas.text(0, 0, "B");
            canvas.glyph(5, 0, ':');
            if (blink_visible_) {
                if (draft_brightness_is_auto_) {
                    canvas.text(8, 0, "AU");
                } else {
                    char buf[8]{};
                    std::snprintf(buf, sizeof(buf), "%u", draft_brightness_pct_);
                    canvas.text(8, 0, buf);
                }
            }
            break;
        case SettingItem::NightMode:
            if (night_field_ == NightEditField::Enabled) {
                canvas.text(0, 0, "NM");
                canvas.glyph(10, 0, ':');
                if (blink_visible_) {
                    canvas.text(13, 0, draft_cfg_.night_mode.enabled ? "ON" : "OF");
                }
            } else if (night_field_ == NightEditField::StartHour || night_field_ == NightEditField::StartMinute) {
                if (night_field_ != NightEditField::StartHour || blink_visible_) {
                    canvas.number(0, 0, draft_cfg_.night_mode.start_hour, 2);
                }
                canvas.glyph(10, 0, ':');
                if (night_field_ != NightEditField::StartMinute || blink_visible_) {
                    canvas.number(13, 0, draft_cfg_.night_mode.start_minute, 2);
                }
            } else {
                if (night_field_ != NightEditField::EndHour || blink_visible_) {
                    canvas.number(0, 0, draft_cfg_.night_mode.end_hour, 2);
                }
                canvas.glyph(10, 0, ':');
                if (night_field_ != NightEditField::EndMinute || blink_visible_) {
                    canvas.number(13, 0, draft_cfg_.night_mode.end_minute, 2);
                }
            }
            break;
        case SettingItem::TempUnit:
            canvas.text(0, 0, "TP");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.text(15, 0, draft_cfg_.temp_unit == services::TempUnit::Fahrenheit ? "F" : "C");
            }
            break;
        case SettingItem::AlarmVolume:
            canvas.text(1, 0, "V");
            if (blink_visible_) {
                char buf[8]{};
                std::snprintf(buf, sizeof(buf), "%3u", draft_cfg_.alarm_volume_percent);
                canvas.text(7, 0, buf);
            }
            break;
        case SettingItem::AlarmSound:
            canvas.text(0, 0, "SD");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.number(15, 0, draft_cfg_.alarm_melody_index + 1, 1);
            }
            break;
        case SettingItem::TimeFormat:
            canvas.text(0, 0, "TF");
            canvas.glyph(10, 0, ':');
            if (blink_visible_) {
                canvas.text(13, 0, draft_cfg_.time_format == services::TimeFormat::Hour12 ? "12" : "24");
            }
            break;
    }
}

void ClockApp::enter_edit_time(uint64_t now_us) {
    if (!clock_service_.get_time(draft_dt_)) {
        draft_dt_ = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
    mode_ = Mode::EditTime;
    time_field_ = TimeField::Hour;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_edit_alarm(uint64_t now_us) {
    draft_alarm_ = alarm_service_.get_alarm(0);
    mode_ = Mode::EditAlarm;
    alarm_field_ = AlarmField::Enabled;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_edit_date(uint64_t now_us) {
    if (!clock_service_.get_time(draft_dt_)) {
        draft_dt_ = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
    mode_ = Mode::EditDate;
    date_field_ = DateField::Year;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_settings_list(uint64_t now_us) {
    mode_ = Mode::SettingsList;
    setting_item_ = SettingItem::ButtonSounds;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::enter_edit_setting(uint64_t now_us) {
    draft_cfg_ = config_;
    draft_brightness_is_auto_ = (config_.brightness_mode == services::BrightnessMode::Auto);
    draft_brightness_pct_ = config_.brightness_percent;
    night_field_ = NightEditField::Enabled;
    mode_ = Mode::EditSetting;
    blink_visible_ = true;
    last_blink_us_ = now_us;
    last_interaction_us_ = now_us;
    dirty_ = true;
}

void ClockApp::adjust_time_field(int delta) {
    if (time_field_ == TimeField::Hour) {
        draft_dt_.hour = wrap_range(draft_dt_.hour + delta, 0, 23);
    } else {
        draft_dt_.minute = wrap_range(draft_dt_.minute + delta, 0, 59);
    }
}

void ClockApp::adjust_date_field(int delta) {
    if (date_field_ == DateField::Year) {
        draft_dt_.year = wrap_range(draft_dt_.year + delta, 2000, 2099);
    } else if (date_field_ == DateField::Month) {
        draft_dt_.month = wrap_range(draft_dt_.month + delta, 1, 12);
    } else {
        const int max_day = drivers::days_in_month(draft_dt_.year, draft_dt_.month);
        draft_dt_.day = wrap_range(draft_dt_.day + delta, 1, max_day);
    }
    const int max_day = drivers::days_in_month(draft_dt_.year, draft_dt_.month);
    if (draft_dt_.day > max_day) {
        draft_dt_.day = max_day;
    }
    draft_dt_.weekday = drivers::compute_weekday(draft_dt_.year, draft_dt_.month, draft_dt_.day);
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

void ClockApp::adjust_setting_value(int delta, uint64_t now_us) {
    switch (setting_item_) {
        case SettingItem::ButtonSounds:
            draft_cfg_.button_sound_enabled = !draft_cfg_.button_sound_enabled;
            sound_service_.set_ui_muted(!draft_cfg_.button_sound_enabled || night_mode_service_.is_quiet_active());
            sound_service_.play_ui_tick(now_us);
            break;
        case SettingItem::HourlyBell:
            draft_cfg_.hourly_chime_enabled = !draft_cfg_.hourly_chime_enabled;
            sound_service_.play_ui_tick(now_us);
            break;
        case SettingItem::Brightness: {
            // 11 states: 0 = Auto, 1..10 = 10%..100%
            int idx = draft_brightness_is_auto_ ? 0 : (draft_brightness_pct_ / 10);
            idx = wrap_range(idx + delta, 0, 10);
            draft_brightness_is_auto_ = (idx == 0);
            if (!draft_brightness_is_auto_) {
                draft_brightness_pct_ = idx * 10;
                brightness_service_.set_mode(services::BrightnessMode::Manual);
                brightness_service_.set_manual_level(
                    services::brightness_percent_to_level(static_cast<uint8_t>(draft_brightness_pct_)));
            } else {
                brightness_service_.set_mode(services::BrightnessMode::Auto);
            }
            sound_service_.play_ui_tick(now_us);
            break;
        }
        case SettingItem::NightMode:
            switch (night_field_) {
                case NightEditField::Enabled:
                    draft_cfg_.night_mode.enabled = !draft_cfg_.night_mode.enabled;
                    break;
                case NightEditField::StartHour:
                    draft_cfg_.night_mode.start_hour =
                        static_cast<uint8_t>(wrap_range(draft_cfg_.night_mode.start_hour + delta, 0, 23));
                    break;
                case NightEditField::StartMinute:
                    draft_cfg_.night_mode.start_minute =
                        static_cast<uint8_t>(wrap_range(draft_cfg_.night_mode.start_minute + delta, 0, 59));
                    break;
                case NightEditField::EndHour:
                    draft_cfg_.night_mode.end_hour =
                        static_cast<uint8_t>(wrap_range(draft_cfg_.night_mode.end_hour + delta, 0, 23));
                    break;
                case NightEditField::EndMinute:
                    draft_cfg_.night_mode.end_minute =
                        static_cast<uint8_t>(wrap_range(draft_cfg_.night_mode.end_minute + delta, 0, 59));
                    break;
            }
            sound_service_.play_ui_tick(now_us);
            break;
        case SettingItem::TempUnit:
            draft_cfg_.temp_unit = (draft_cfg_.temp_unit == services::TempUnit::Celsius)
                                       ? services::TempUnit::Fahrenheit
                                       : services::TempUnit::Celsius;
            sound_service_.play_ui_tick(now_us);
            break;
        case SettingItem::AlarmVolume:
            draft_cfg_.alarm_volume_percent =
                static_cast<uint8_t>(wrap_range(static_cast<int>(draft_cfg_.alarm_volume_percent) + delta * 10, 10, 100));
            sound_service_.set_volume_percent(draft_cfg_.alarm_volume_percent);
            sound_service_.play_volume_sample(now_us);
            break;
        case SettingItem::AlarmSound:
            draft_cfg_.alarm_melody_index = static_cast<uint8_t>(
                wrap_range(static_cast<int>(draft_cfg_.alarm_melody_index) + delta,
                           0, static_cast<int>(services::SoundService::kMelodyCount) - 1));
            sound_service_.set_alarm_melody(draft_cfg_.alarm_melody_index);
            sound_service_.play_melody_preview(draft_cfg_.alarm_melody_index, now_us);
            break;
        case SettingItem::TimeFormat:
            draft_cfg_.time_format = (draft_cfg_.time_format == services::TimeFormat::Hour24)
                                         ? services::TimeFormat::Hour12
                                         : services::TimeFormat::Hour24;
            sound_service_.play_ui_tick(now_us);
            break;
    }
}

void ClockApp::commit_time() {
    drivers::DateTime latest{};
    if (clock_service_.get_time(latest)) {
        latest.hour = draft_dt_.hour;
        latest.minute = draft_dt_.minute;
        latest.second = 0;
        clock_service_.set_time(latest);
    } else {
        draft_dt_.second = 0;
        clock_service_.set_time(draft_dt_);
    }
}

void ClockApp::commit_date() {
    drivers::DateTime latest{};
    if (clock_service_.get_time(latest)) {
        latest.year = draft_dt_.year;
        latest.month = draft_dt_.month;
        latest.day = draft_dt_.day;
        latest.weekday = drivers::compute_weekday(latest.year, latest.month, latest.day);
        clock_service_.set_time(latest);
    } else {
        draft_dt_.weekday = drivers::compute_weekday(draft_dt_.year, draft_dt_.month, draft_dt_.day);
        clock_service_.set_time(draft_dt_);
    }
}

void ClockApp::commit_alarm() {
    alarm_service_.set_alarm(0, draft_alarm_);
    config_.alarm0 = draft_alarm_;
    config_service_.save_if_changed(config_);
}

void ClockApp::commit_setting() {
    if (sound_service_.active_priority() == services::SoundPriority::Preview) {
        sound_service_.stop_all();
    }
    draft_cfg_.brightness_mode = draft_brightness_is_auto_
                                     ? services::BrightnessMode::Auto
                                     : services::BrightnessMode::Manual;
    draft_cfg_.brightness_percent = static_cast<uint8_t>(draft_brightness_pct_);
    config_ = draft_cfg_;
    apply_config_to_services();
    config_service_.save_if_changed(config_);
}

void ClockApp::cancel_setting() {
    if (sound_service_.active_priority() == services::SoundPriority::Preview) {
        sound_service_.stop_all();
    }
    apply_config_to_services();
}

void ClockApp::apply_config_to_services() {
    brightness_service_.set_mode(config_.brightness_mode);
    brightness_service_.set_manual_level(services::brightness_percent_to_level(config_.brightness_percent));
    sound_service_.set_volume_percent(config_.alarm_volume_percent);
    sound_service_.set_alarm_melody(config_.alarm_melody_index);
    sound_service_.set_ui_muted(!config_.button_sound_enabled || night_mode_service_.is_quiet_active());
    alarm_service_.set_hourly_chime_enabled(config_.hourly_chime_enabled);
    alarm_service_.set_alarm(0, config_.alarm0);
    night_mode_service_.set_config(config_.night_mode);
}

}  // namespace apps
