#include "apps/screens/settings_screen.hpp"

#include <array>
#include <cstdio>

#include "domain/math_utils.hpp"
#include "services/config_codec.hpp"
#include "ui/time_display.hpp"

namespace apps {

namespace {

struct SettingDescriptor {
    bool editable;
    uint8_t (*field_count)(const domain::AppConfig& draft);
    void (*render_summary)(ui::Canvas& canvas, const ScreenContext& ctx);
    void (*render_edit)(ui::Canvas& canvas,
                        const domain::AppConfig& draft,
                        uint8_t field_idx,
                        bool blink_visible);
    void (*adjust)(ScreenContext& ctx,
                   domain::AppConfig& draft,
                   uint8_t field_idx,
                   int delta,
                   uint64_t now_us);
};

uint8_t single_field(const domain::AppConfig&) {
    return 1;
}

void render_colon_value(ui::Canvas& canvas,
                        const char* prefix,
                        const char* value,
                        int value_x,
                        bool blink_visible) {
    canvas.text(0, 0, prefix);
    canvas.glyph(10, 0, ':');
    if (blink_visible) {
        canvas.text(value_x, 0, value);
    }
}

void render_button_sounds_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    canvas.text(0, 0, ctx.config.button_sound_enabled ? "BP:ON" : "BP:OF");
}

void render_button_sounds_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    render_colon_value(canvas, "BP", draft.button_sound_enabled ? "ON" : "OF", 13, blink);
}

void adjust_button_sounds(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int, uint64_t now_us) {
    draft.button_sound_enabled = !draft.button_sound_enabled;
    ctx.sound.set_ui_muted(!draft.button_sound_enabled || ctx.night_mode.is_quiet_active());
    ctx.sound.play_ui_tick(now_us);
}

void render_hourly_bell_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    canvas.set_indicator(ui::StatusIndicator::HourlyChime, ctx.config.hourly_chime_enabled);
    canvas.text(0, 0, ctx.config.hourly_chime_enabled ? "HB:ON" : "HB:OF");
}

void render_hourly_bell_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    canvas.set_indicator(ui::StatusIndicator::HourlyChime, draft.hourly_chime_enabled);
    render_colon_value(canvas, "HB", draft.hourly_chime_enabled ? "ON" : "OF", 13, blink);
}

void adjust_hourly_bell(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int, uint64_t now_us) {
    draft.hourly_chime_enabled = !draft.hourly_chime_enabled;
    ctx.sound.play_ui_tick(now_us);
}

void render_brightness_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    const bool is_auto = (ctx.config.brightness_mode == domain::BrightnessMode::Auto);
    canvas.set_indicator(ui::StatusIndicator::AutoLight, is_auto);
    if (is_auto) {
        canvas.text(0, 0, "B:AU");
        return;
    }
    char buf[10]{};
    std::snprintf(buf, sizeof(buf), "B:%u", ctx.config.brightness_percent);
    canvas.text(0, 0, buf);
}

void render_brightness_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    const bool is_auto = (draft.brightness_mode == domain::BrightnessMode::Auto);
    canvas.set_indicator(ui::StatusIndicator::AutoLight, is_auto);
    canvas.text(0, 0, "B");
    canvas.glyph(5, 0, ':');
    if (!blink) {
        return;
    }
    if (is_auto) {
        canvas.text(8, 0, "AU");
        return;
    }
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u", draft.brightness_percent);
    canvas.text(8, 0, buf);
}

void adjust_brightness(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int delta, uint64_t now_us) {
    int idx = (draft.brightness_mode == domain::BrightnessMode::Auto) ? 0 : (draft.brightness_percent / 10);
    idx = domain::wrap_range(idx + delta, 0, 10);
    if (idx == 0) {
        draft.brightness_mode = domain::BrightnessMode::Auto;
        ctx.brightness.set_mode(domain::BrightnessMode::Auto);
    } else {
        draft.brightness_mode = domain::BrightnessMode::Manual;
        draft.brightness_percent = static_cast<uint8_t>(idx * 10);
        ctx.brightness.set_mode(domain::BrightnessMode::Manual);
        ctx.brightness.set_manual_level(services::brightness_percent_to_level(draft.brightness_percent));
    }
    ctx.sound.play_ui_tick(now_us);
}

uint8_t night_mode_field_count(const domain::AppConfig& draft) {
    return draft.night_mode.enabled ? 5 : 1;
}

void render_night_mode_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    canvas.text(0, 0, ctx.config.night_mode.enabled ? "NM:ON" : "NM:OF");
}

void render_night_mode_edit(ui::Canvas& canvas,
                          const domain::AppConfig& draft,
                          uint8_t field_idx,
                          bool blink) {
    if (field_idx == 0) {
        render_colon_value(canvas, "NM", draft.night_mode.enabled ? "ON" : "OF", 13, blink);
        return;
    }
    if (field_idx == 1 || field_idx == 2) {
        ui::draw_hhmm(canvas,
                      draft.night_mode.start_hour,
                      draft.night_mode.start_minute,
                      domain::TimeFormat::Hour24,
                      true,
                      field_idx != 1 || blink,
                      field_idx != 2 || blink);
        return;
    }
    ui::draw_hhmm(canvas,
                  draft.night_mode.end_hour,
                  draft.night_mode.end_minute,
                  domain::TimeFormat::Hour24,
                  true,
                  field_idx != 3 || blink,
                  field_idx != 4 || blink);
}

void adjust_night_mode(ScreenContext& ctx,
                       domain::AppConfig& draft,
                       uint8_t field_idx,
                       int delta,
                       uint64_t now_us) {
    switch (field_idx) {
        case 0:
            draft.night_mode.enabled = !draft.night_mode.enabled;
            break;
        case 1:
            draft.night_mode.start_hour =
                static_cast<uint8_t>(domain::wrap_range(draft.night_mode.start_hour + delta, 0, 23));
            break;
        case 2:
            draft.night_mode.start_minute =
                static_cast<uint8_t>(domain::wrap_range(draft.night_mode.start_minute + delta, 0, 59));
            break;
        case 3:
            draft.night_mode.end_hour =
                static_cast<uint8_t>(domain::wrap_range(draft.night_mode.end_hour + delta, 0, 23));
            break;
        case 4:
            draft.night_mode.end_minute =
                static_cast<uint8_t>(domain::wrap_range(draft.night_mode.end_minute + delta, 0, 59));
            break;
        default:
            break;
    }
    ctx.sound.play_ui_tick(now_us);
}

void render_temp_unit_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    canvas.text(0, 0, ctx.config.temp_unit == domain::TempUnit::Fahrenheit ? "TP: F" : "TP: C");
}

void render_temp_unit_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    render_colon_value(canvas, "TP", draft.temp_unit == domain::TempUnit::Fahrenheit ? "F" : "C", 15, blink);
}

void adjust_temp_unit(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int, uint64_t now_us) {
    draft.temp_unit = (draft.temp_unit == domain::TempUnit::Celsius)
                          ? domain::TempUnit::Fahrenheit
                          : domain::TempUnit::Celsius;
    ctx.sound.play_ui_tick(now_us);
}

void render_alarm_volume_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    char buf[10]{};
    std::snprintf(buf, sizeof(buf), "V%3u", ctx.config.alarm_volume_percent);
    canvas.text(1, 0, buf);
}

void render_alarm_volume_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    canvas.text(1, 0, "V");
    if (blink) {
        char buf[8]{};
        std::snprintf(buf, sizeof(buf), "%3u", draft.alarm_volume_percent);
        canvas.text(7, 0, buf);
    }
}

void adjust_alarm_volume(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int delta, uint64_t now_us) {
    draft.alarm_volume_percent = static_cast<uint8_t>(
        domain::wrap_range(static_cast<int>(draft.alarm_volume_percent) + delta * 10, 10, 100));
    ctx.sound.set_volume_percent(draft.alarm_volume_percent);
    ctx.sound.play_volume_sample(now_us);
}

void render_alarm_sound_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    char buf[10]{};
    std::snprintf(buf, sizeof(buf), "SD: %u", static_cast<unsigned>(ctx.config.alarm_melody_index + 1u));
    canvas.text(0, 0, buf);
}

void render_alarm_sound_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    canvas.text(0, 0, "SD");
    canvas.glyph(10, 0, ':');
    if (blink) {
        canvas.number(15, 0, draft.alarm_melody_index + 1, 1);
    }
}

void adjust_alarm_sound(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int delta, uint64_t now_us) {
    draft.alarm_melody_index = static_cast<uint8_t>(
        domain::wrap_range(static_cast<int>(draft.alarm_melody_index) + delta,
                           0, static_cast<int>(services::SoundService::kMelodyCount) - 1));
    ctx.sound.set_alarm_melody(draft.alarm_melody_index);
    ctx.sound.play_melody_preview(draft.alarm_melody_index, now_us);
}

void render_time_format_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    canvas.text(0, 0, ctx.config.time_format == domain::TimeFormat::Hour12 ? "TF:12" : "TF:24");
}

void render_time_format_edit(ui::Canvas& canvas, const domain::AppConfig& draft, uint8_t, bool blink) {
    render_colon_value(canvas, "TF", draft.time_format == domain::TimeFormat::Hour12 ? "12" : "24", 13, blink);
}

void adjust_time_format(ScreenContext& ctx, domain::AppConfig& draft, uint8_t, int, uint64_t now_us) {
    draft.time_format = (draft.time_format == domain::TimeFormat::Hour24)
                            ? domain::TimeFormat::Hour12
                            : domain::TimeFormat::Hour24;
    ctx.sound.play_ui_tick(now_us);
}

void render_loop_freq_summary(ui::Canvas& canvas, const ScreenContext& ctx) {
    const uint32_t millihz = (ctx.loop_freq != nullptr) ? ctx.loop_freq->avg_millihz() : 0u;
    char buf[10]{};
    if (millihz < 10'000u) {
        const unsigned tenths = (millihz + 50u) / 100u;
        std::snprintf(buf, sizeof(buf), "F:%u.%u", tenths / 10u, tenths % 10u);
    } else if (millihz < 999'500u) {
        const unsigned hz = (millihz + 500u) / 1000u;
        std::snprintf(buf, sizeof(buf), "F:%u", hz);
    } else {
        const unsigned tenths_k = (millihz + 50'000u) / 100'000u;
        std::snprintf(buf, sizeof(buf), "F%u.%uK", tenths_k / 10u, tenths_k % 10u);
    }
    canvas.text(0, 0, buf);
}

constexpr std::array<SettingDescriptor, 9> kSettings = {{
    {true, single_field, render_button_sounds_summary, render_button_sounds_edit, adjust_button_sounds},
    {true, single_field, render_hourly_bell_summary, render_hourly_bell_edit, adjust_hourly_bell},
    {true, single_field, render_brightness_summary, render_brightness_edit, adjust_brightness},
    {true, night_mode_field_count, render_night_mode_summary, render_night_mode_edit, adjust_night_mode},
    {true, single_field, render_temp_unit_summary, render_temp_unit_edit, adjust_temp_unit},
    {true, single_field, render_alarm_volume_summary, render_alarm_volume_edit, adjust_alarm_volume},
    {true, single_field, render_alarm_sound_summary, render_alarm_sound_edit, adjust_alarm_sound},
    {true, single_field, render_time_format_summary, render_time_format_edit, adjust_time_format},
    {false, single_field, render_loop_freq_summary, nullptr, nullptr},
}};

}  // namespace

SettingsScreen::SettingsScreen(ScreenContext& ctx) : ctx_(ctx), sequence_(ctx) {}

void SettingsScreen::on_enter(uint64_t) {
    editor_.stop();
    mode_ = Mode::Title;
    setting_idx_ = 0;
}

void SettingsScreen::cancel_edit() {
    if (mode_ == Mode::Edit) {
        sequence_.cancel();
        editor_.stop();
    }
    mode_ = Mode::Title;
}

ScreenAction SettingsScreen::handle_event(const drivers::ButtonEvent& event) {
    switch (mode_) {
        case Mode::Title:
            return handle_title_event(event);
        case Mode::List:
            return handle_list_event(event);
        case Mode::Edit:
            return handle_edit_event(event);
    }
    return ScreenAction::None;
}

ScreenAction SettingsScreen::handle_title_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        mode_ = Mode::List;
        setting_idx_ = 0;
        ctx_.sound.play_ui_tick(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::None;
}

ScreenAction SettingsScreen::handle_list_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        mode_ = Mode::Title;
        ctx_.sound.play_ui_navigate(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    if (event.button == drivers::Button::Next && event.type == drivers::ButtonEventType::Click) {
        setting_idx_ = static_cast<uint8_t>(
            domain::wrap_range(static_cast<int>(setting_idx_) + 1, 0, static_cast<int>(kSettings.size()) - 1));
        ctx_.sound.play_ui_navigate(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::Click) {
        setting_idx_ = static_cast<uint8_t>(
            domain::wrap_range(static_cast<int>(setting_idx_) - 1, 0, static_cast<int>(kSettings.size()) - 1));
        ctx_.sound.play_ui_navigate(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        if (!kSettings[setting_idx_].editable) {
            ctx_.sound.play_ui_tick(event.timestamp_us);
            return ScreenAction::Consumed;
        }
        sequence_.start(setting_idx_);
        editor_.start(sequence_);
        mode_ = Mode::Edit;
        ctx_.sound.play_ui_tick(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::Consumed;
}

ScreenAction SettingsScreen::handle_edit_event(const drivers::ButtonEvent& event) {
    const ui::EditResult res = editor_.handle_event(event, ctx_.sound);
    if (res != ui::EditResult::InProgress) {
        mode_ = Mode::List;
    }
    return ScreenAction::Consumed;
}

void SettingsScreen::render(ui::Canvas& canvas, bool blink_visible) const {
    if (mode_ == Mode::Title) {
        canvas.text(3, 0, "SET");
        return;
    }
    if (mode_ == Mode::List) {
        kSettings[setting_idx_].render_summary(canvas, ctx_);
        return;
    }
    editor_.render(canvas, blink_visible);
}

void SettingsScreen::SettingEditSequence::start(uint8_t setting_idx) {
    setting_idx_ = setting_idx;
    draft_ = ctx_.config;
}

uint8_t SettingsScreen::SettingEditSequence::field_count() const {
    return kSettings[setting_idx_].field_count(draft_);
}

void SettingsScreen::SettingEditSequence::adjust_field(uint8_t field_idx, int delta, uint64_t now_us) {
    kSettings[setting_idx_].adjust(ctx_, draft_, field_idx, delta, now_us);
}

void SettingsScreen::SettingEditSequence::render_field(ui::Canvas& canvas,
                                                       uint8_t field_idx,
                                                       bool blink_visible) const {
    kSettings[setting_idx_].render_edit(canvas, draft_, field_idx, blink_visible);
}

void SettingsScreen::SettingEditSequence::commit() {
    if (ctx_.sound.active_priority() == services::SoundPriority::Preview) {
        ctx_.sound.stop_all();
    }
    ctx_.config = draft_;
    ctx_.settings.save_and_apply(true);
}

void SettingsScreen::SettingEditSequence::cancel() {
    if (ctx_.sound.active_priority() == services::SoundPriority::Preview) {
        ctx_.sound.stop_all();
    }
    ctx_.settings.apply();
}

}  // namespace apps
