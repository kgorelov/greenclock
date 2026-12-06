#include "cli/cli_schema.hpp"

#include <array>

#include "cli/sound_lab.hpp"
#include "domain/string_utils.hpp"
#include "domain/temperature.hpp"
#include "domain/time_types.hpp"
#include "services/sound/synth_patch.hpp"

namespace cli {

namespace {

constexpr const char* kValuesOnOff[] = {"on", "off"};
constexpr const char* kValuesFormat[] = {"24", "12", "am/pm"};
constexpr const char* kValuesDays[] = {"all", "weekdays", "weekends"};
constexpr const char* kValuesTempUnit[] = {"C", "F"};
constexpr const char* kValuesBrightMode[] = {"auto", "manual"};
constexpr const char* kValuesPercent[] = {"10", "20", "30", "40", "50", "60", "70", "80", "90", "100"};

bool parse_date_ymd(std::string_view s, int& year, int& month, int& day) {
    const size_t d1 = s.find('-');
    if (d1 == std::string_view::npos) {
        return false;
    }
    const std::string_view rest = s.substr(d1 + 1);
    const size_t d2 = rest.find('-');
    if (d2 == std::string_view::npos) {
        return false;
    }
    uint16_t y = 0, m = 0, d = 0;
    if (!domain::parse_u16_range(s.substr(0, d1), 1970, 2199, y) ||
        !domain::parse_u16_range(rest.substr(0, d2), 1, 12, m) ||
        !domain::parse_u16_range(rest.substr(d2 + 1), 1, 31, d)) {
        return false;
    }
    year = static_cast<int>(y);
    month = static_cast<int>(m);
    day = static_cast<int>(d);
    return true;
}

void fmt_clock_time(const CliServices& s, CliWriter& out, bool) {
    drivers::DateTime dt{};
    if (!s.clock.get_time(dt)) {
        out.write("INVALID");
        return;
    }
    out.fmt("%02d:%02d:%02d", dt.hour, dt.minute, dt.second);
}

bool set_clock_time(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    int h = 0, m = 0, sec = 0;
    bool hs = false;
    if (!domain::parse_hhmm_or_hhmmss(val, h, m, sec, hs)) {
        err.fmt("Invalid time '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.dt.hour = h;
    ctx.dt.minute = m;
    ctx.dt.second = sec;
    ctx.time_changed = true;
    return true;
}

void fmt_clock_format(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.time_format == domain::TimeFormat::Hour12 ? "12" : "24");
}

bool set_clock_format(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (domain::eq_ci(val, "24") || domain::eq_ci(val, "24h")) {
        ctx.services.config.time_format = domain::TimeFormat::Hour24;
        return true;
    }
    if (domain::eq_ci(val, "12") || domain::eq_ci(val, "12h") || domain::starts_with_ci("am/pm", val)) {
        ctx.services.config.time_format = domain::TimeFormat::Hour12;
        return true;
    }
    err.fmt("Invalid format '%.*s'\r\n", static_cast<int>(val.size()), val.data());
    return false;
}

void fmt_hourly_bell(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.hourly_chime_enabled ? "on" : "off");
}

bool set_hourly_bell(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        err.fmt("Invalid hourly-bell '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.hourly_chime_enabled = b;
    return true;
}

void fmt_alarm_enabled(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.alarm0.enabled ? "on" : "off");
}

bool set_alarm_enabled(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        err.fmt("Invalid enabled '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.alarm0.enabled = b;
    return true;
}

void fmt_alarm_time(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%02u:%02u", s.config.alarm0.hour, s.config.alarm0.minute);
}

bool set_alarm_time(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    int h = 0, m = 0, sec = 0;
    bool hs = false;
    if (!domain::parse_hhmm_or_hhmmss(val, h, m, sec, hs)) {
        err.fmt("Invalid time '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.alarm0.hour = static_cast<uint8_t>(h);
    ctx.services.config.alarm0.minute = static_cast<uint8_t>(m);
    return true;
}

void fmt_sound_melody(const CliServices& s, CliWriter& out, bool for_export) {
    if (for_export) {
        out.fmt("%u", static_cast<unsigned>(s.config.alarm_melody_index + 1u));
        return;
    }
    out.write(services::SoundService::melody_name(s.config.alarm_melody_index));
}

bool set_sound_melody(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    uint8_t mel = 0;
    if (!parse_melody_id(val, mel)) {
        err.fmt("Invalid sound '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.alarm_melody_index = mel;
    return true;
}

void fmt_alarm_days(const CliServices& s, CliWriter& out, bool) {
    out.write(domain::weekday_mask::preset_name(s.config.alarm0.weekday_mask));
}

bool set_alarm_days(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    uint8_t mask = 0;
    if (!domain::weekday_mask::parse_preset(val, mask)) {
        err.fmt("Invalid days '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.alarm0.weekday_mask = mask;
    return true;
}

void fmt_date(const CliServices& s, CliWriter& out, bool) {
    drivers::DateTime dt{};
    if (!s.clock.get_time(dt)) {
        out.write("INVALID");
        return;
    }
    out.fmt("%04d-%02d-%02d", dt.year, dt.month, dt.day);
}

bool set_date(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    int y = 0, m = 0, d = 0;
    if (!parse_date_ymd(val, y, m, d)) {
        err.fmt("Invalid date '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.dt.year = y;
    ctx.dt.month = m;
    ctx.dt.day = d;
    ctx.dt.weekday = drivers::compute_weekday(y, m, d);
    if (!drivers::is_valid_datetime(ctx.dt)) {
        err.fmt("Invalid calendar date '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.time_changed = true;
    return true;
}

void fmt_weekday(const CliServices& s, CliWriter& out, bool) {
    drivers::DateTime dt{};
    if (!s.clock.get_time(dt)) {
        out.write("INVALID");
        return;
    }
    out.fmt("%d", dt.weekday);
}

void fmt_temperature(const CliServices& s, CliWriter& out, bool) {
    float temp_c = 0.0f;
    if (!s.clock.get_temperature_c(temp_c)) {
        out.write("INVALID");
        return;
    }
    const float val = domain::convert_temperature(temp_c, s.config.temp_unit);
    out.fmt("%.2f", static_cast<double>(val));
}

void fmt_temp_unit(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%c", domain::temp_unit_char(s.config.temp_unit));
}

bool set_temp_unit(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (domain::starts_with_ci("celsius", val)) {
        ctx.services.config.temp_unit = domain::TempUnit::Celsius;
        return true;
    }
    if (domain::starts_with_ci("fahrenheit", val)) {
        ctx.services.config.temp_unit = domain::TempUnit::Fahrenheit;
        return true;
    }
    err.fmt("Invalid unit '%.*s'\r\n", static_cast<int>(val.size()), val.data());
    return false;
}

void fmt_bright_mode(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.brightness_mode == domain::BrightnessMode::Auto ? "auto" : "manual");
}

bool set_bright_mode(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (domain::starts_with_ci("auto", val)) {
        ctx.services.config.brightness_mode = domain::BrightnessMode::Auto;
        return true;
    }
    if (domain::starts_with_ci("manual", val)) {
        ctx.services.config.brightness_mode = domain::BrightnessMode::Manual;
        return true;
    }
    err.fmt("Invalid mode '%.*s' (use auto or manual)\r\n", static_cast<int>(val.size()), val.data());
    return false;
}

void fmt_bright_level(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", s.config.brightness_percent);
}

bool set_bright_level(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    uint8_t pct = 50;
    if (!domain::parse_percent_step(val, pct)) {
        err.fmt("Invalid level '%.*s' (use 10..100 step 10)\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.brightness_percent = pct;
    return true;
}

void fmt_button_sounds(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.button_sound_enabled ? "on" : "off");
}

bool set_button_sounds(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        err.fmt("Invalid enabled '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.button_sound_enabled = b;
    return true;
}

void fmt_sound_volume(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", s.config.alarm_volume_percent);
}

bool set_sound_volume(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    uint8_t pct = 80;
    if (!domain::parse_percent_step(val, pct)) {
        err.fmt("Invalid volume '%.*s' (use 10..100 step 10)\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.alarm_volume_percent = pct;
    return true;
}

void fmt_night_enabled(const CliServices& s, CliWriter& out, bool) {
    out.write(s.config.night_mode.enabled ? "on" : "off");
}

bool set_night_enabled(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        err.fmt("Invalid enabled '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.night_mode.enabled = b;
    return true;
}

void fmt_night_start(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%02u:%02u", s.config.night_mode.start_hour, s.config.night_mode.start_minute);
}

bool set_night_start(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    int h = 0, m = 0, sec = 0;
    bool hs = false;
    if (!domain::parse_hhmm_or_hhmmss(val, h, m, sec, hs)) {
        err.fmt("Invalid start '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.night_mode.start_hour = static_cast<uint8_t>(h);
    ctx.services.config.night_mode.start_minute = static_cast<uint8_t>(m);
    return true;
}

void fmt_night_end(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%02u:%02u", s.config.night_mode.end_hour, s.config.night_mode.end_minute);
}

bool set_night_end(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    int h = 0, m = 0, sec = 0;
    bool hs = false;
    if (!domain::parse_hhmm_or_hhmmss(val, h, m, sec, hs)) {
        err.fmt("Invalid end '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.config.night_mode.end_hour = static_cast<uint8_t>(h);
    ctx.services.config.night_mode.end_minute = static_cast<uint8_t>(m);
    return true;
}

void fmt_night_override(const CliServices& s, CliWriter& out, bool) {
    const char* ov = "auto";
    if (s.night_mode.override_mode() == services::NightOverride::ForceOn) {
        ov = "on";
    } else if (s.night_mode.override_mode() == services::NightOverride::ForceOff) {
        ov = "off";
    }
    out.write(ov);
}

bool set_night_override(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    services::NightOverride ov{};
    if (!parse_night_override(val, ov)) {
        err.fmt("Invalid switch mode '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.night_mode.set_override(ov);
    return true;
}

void fmt_night_active(const CliServices& s, CliWriter& out, bool) {
    out.write(s.night_mode.is_active() ? "yes" : "no");
}

services::PatchId active_patch_id(const CliServices& s) {
    return (s.sound_lab != nullptr) ? s.sound_lab->active_patch() : services::PatchId::LeadSquare;
}

const services::SynthPatch& active_patch(const CliServices& s) {
    return services::get_synth_patch(active_patch_id(s));
}

services::SynthPatch& mutable_active_patch(const CliServices& s) {
    return services::get_mutable_synth_patch(active_patch_id(s));
}

bool set_patch_u16(std::string_view val,
                   uint16_t min_v,
                   uint16_t max_v,
                   uint16_t& target,
                   CliWriter& err) {
    uint16_t parsed = 0;
    if (!domain::parse_u16_range(val, min_v, max_v, parsed)) {
        err.fmt("Invalid value '%.*s' (use %u..%u)\r\n",
                static_cast<int>(val.size()),
                val.data(),
                static_cast<unsigned>(min_v),
                static_cast<unsigned>(max_v));
        return false;
    }
    target = parsed;
    return true;
}

bool set_patch_u8(std::string_view val,
                  uint16_t min_v,
                  uint16_t max_v,
                  uint8_t& target,
                  CliWriter& err) {
    uint16_t parsed = 0;
    if (!set_patch_u16(val, min_v, max_v, parsed, err)) {
        return false;
    }
    target = static_cast<uint8_t>(parsed);
    return true;
}

bool set_patch_i8(std::string_view val,
                  int32_t min_v,
                  int32_t max_v,
                  int8_t& target,
                  CliWriter& err) {
    int32_t parsed = 0;
    if (!domain::parse_i32_range(val, min_v, max_v, parsed)) {
        err.fmt("Invalid value '%.*s' (use %ld..%ld)\r\n",
                static_cast<int>(val.size()),
                val.data(),
                static_cast<long>(min_v),
                static_cast<long>(max_v));
        return false;
    }
    target = static_cast<int8_t>(parsed);
    return true;
}

bool set_patch_bool(std::string_view val, bool& target, CliWriter& err) {
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        err.fmt("Invalid boolean '%.*s' (use on/off)\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    target = b;
    return true;
}

void fmt_synth_patch(const CliServices& s, CliWriter& out, bool) {
    out.write(active_patch(s).name);
}

bool set_synth_patch(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (ctx.services.sound_lab == nullptr) {
        err.write("Sound lab unavailable\r\n");
        return false;
    }
    services::PatchId id{};
    if (!services::parse_patch_id(val, id)) {
        err.fmt("Invalid patch '%.*s'\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.sound_lab->set_active_patch(id);
    return true;
}

void fmt_synth_note_ms(const CliServices& s, CliWriter& out, bool) {
    const uint16_t ms = (s.sound_lab != nullptr) ? s.sound_lab->default_note_ms() : 180;
    out.fmt("%u", static_cast<unsigned>(ms));
}

bool set_synth_note_ms(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (ctx.services.sound_lab == nullptr) {
        err.write("Sound lab unavailable\r\n");
        return false;
    }
    uint16_t ms = 180;
    if (!domain::parse_u16_range(val, 10, 5000, ms)) {
        err.fmt("Invalid note-ms '%.*s' (use 10..5000)\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.sound_lab->set_default_note_ms(ms);
    return true;
}

void fmt_synth_velocity(const CliServices& s, CliWriter& out, bool) {
    const uint8_t vel = (s.sound_lab != nullptr) ? s.sound_lab->default_velocity() : 115;
    out.fmt("%u", static_cast<unsigned>(vel));
}

bool set_synth_velocity(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    if (ctx.services.sound_lab == nullptr) {
        err.write("Sound lab unavailable\r\n");
        return false;
    }
    uint16_t vel = 115;
    if (!domain::parse_u16_range(val, 1, 127, vel)) {
        err.fmt("Invalid velocity '%.*s' (use 1..127)\r\n", static_cast<int>(val.size()), val.data());
        return false;
    }
    ctx.services.sound_lab->set_default_velocity(static_cast<uint8_t>(vel));
    return true;
}

void fmt_patch_osc_mode(const CliServices& s, CliWriter& out, bool) {
    out.write(services::osc_mode_name(active_patch(s).osc_mode));
}

bool set_patch_osc_mode(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    auto& p = mutable_active_patch(ctx.services);
    if (domain::starts_with_ci("pulse", val)) {
        p.osc_mode = services::SynthOscMode::Pulse;
        return true;
    }
    if (domain::starts_with_ci("sweep", val)) {
        p.osc_mode = services::SynthOscMode::SweepDown;
        return true;
    }
    if (domain::starts_with_ci("noise", val)) {
        p.osc_mode = services::SynthOscMode::Noise;
        return true;
    }
    err.fmt("Invalid osc-mode '%.*s' (use pulse, sweep, noise)\r\n", static_cast<int>(val.size()), val.data());
    return false;
}

void fmt_patch_priority(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).priority));
}
bool set_patch_priority(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 10, mutable_active_patch(ctx.services).priority, err);
}

void fmt_patch_sweep_start(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).sweep_start_hz));
}
bool set_patch_sweep_start(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 20000, mutable_active_patch(ctx.services).sweep_start_hz, err);
}

void fmt_patch_sweep_end(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).sweep_end_hz));
}
bool set_patch_sweep_end(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 20000, mutable_active_patch(ctx.services).sweep_end_hz, err);
}

void fmt_patch_sweep_ms(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).sweep_ms));
}
bool set_patch_sweep_ms(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).sweep_ms, err);
}

void fmt_patch_scoop(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%d", static_cast<int>(active_patch(s).onset_scoop_permille));
}
bool set_patch_scoop(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_i8(val, -127, 127, mutable_active_patch(ctx.services).onset_scoop_permille, err);
}

void fmt_patch_scoop_ms(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).onset_scoop_ms));
}
bool set_patch_scoop_ms(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 1000, mutable_active_patch(ctx.services).onset_scoop_ms, err);
}

void fmt_patch_vib_depth(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).vibrato_depth_permille));
}
bool set_patch_vib_depth(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 255, mutable_active_patch(ctx.services).vibrato_depth_permille, err);
}

void fmt_patch_vib_delay(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).vibrato_delay_ms));
}
bool set_patch_vib_delay(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).vibrato_delay_ms, err);
}

void fmt_patch_vib_period(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).vibrato_period_ms));
}
bool set_patch_vib_period(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).vibrato_period_ms, err);
}

void fmt_patch_duty_start(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).filter.duty_start_pct));
}
bool set_patch_duty_start(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 100, mutable_active_patch(ctx.services).filter.duty_start_pct, err);
}

void fmt_patch_duty_sustain(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).filter.duty_sustain_pct));
}
bool set_patch_duty_sustain(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 100, mutable_active_patch(ctx.services).filter.duty_sustain_pct, err);
}

void fmt_patch_filter_ms(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).filter.sweep_ms));
}
bool set_patch_filter_ms(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).filter.sweep_ms, err);
}

void fmt_patch_shimmer_depth(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).filter.shimmer_depth));
}
bool set_patch_shimmer_depth(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 100, mutable_active_patch(ctx.services).filter.shimmer_depth, err);
}

void fmt_patch_shimmer_ms(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).filter.shimmer_period_ms));
}
bool set_patch_shimmer_ms(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).filter.shimmer_period_ms, err);
}

void fmt_patch_attack(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).env.attack_ms));
}
bool set_patch_attack(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).env.attack_ms, err);
}

void fmt_patch_decay(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).env.decay_ms));
}
bool set_patch_decay(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).env.decay_ms, err);
}

void fmt_patch_sustain(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).env.sustain_pct));
}
bool set_patch_sustain(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u8(val, 0, 100, mutable_active_patch(ctx.services).env.sustain_pct, err);
}

void fmt_patch_release(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).env.release_ms));
}
bool set_patch_release(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 5000, mutable_active_patch(ctx.services).env.release_ms, err);
}

void fmt_patch_max_dur(const CliServices& s, CliWriter& out, bool) {
    out.fmt("%u", static_cast<unsigned>(active_patch(s).env.max_duration_ms));
}
bool set_patch_max_dur(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_u16(val, 0, 10000, mutable_active_patch(ctx.services).env.max_duration_ms, err);
}

void fmt_patch_freq_comp(const CliServices& s, CliWriter& out, bool) {
    out.write(active_patch(s).freq_compensate_duty ? "on" : "off");
}
bool set_patch_freq_comp(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_bool(val, mutable_active_patch(ctx.services).freq_compensate_duty, err);
}

void fmt_patch_is_bass(const CliServices& s, CliWriter& out, bool) {
    out.write(active_patch(s).is_bass ? "on" : "off");
}
bool set_patch_is_bass(CliMutationContext& ctx, std::string_view val, CliWriter& err) {
    return set_patch_bool(val, mutable_active_patch(ctx.services).is_bass, err);
}

const char* resolve_positional_field(DirId dir, std::string_view val, CliServices& services) {
    switch (dir) {
        case DirId::Date:
            return "date";
        case DirId::Temperature:
            return "unit";
        case DirId::SettingsButtonSounds:
            return "enabled";
        case DirId::SettingsBrightness:
            if (domain::starts_with_ci("auto", val) || domain::starts_with_ci("manual", val)) {
                return "mode";
            }
            services.config.brightness_mode = domain::BrightnessMode::Manual;
            return "level";
        default:
            return nullptr;
    }
}

}  // namespace

const char* const kValuesSound[] = {
    "1", "2", "3", "4", "5", "6", "7", "8",
    "gentle", "classic", "chime", "urgent",
    "pacman", "tetris", "mario", "mortalkombat",
};
const size_t kValuesSoundCount = sizeof(kValuesSound) / sizeof(kValuesSound[0]);

const char* const kValuesDiagSubcmds[] = {"dc", "tone", "burst", "sweep", "env", "suite"};
const size_t kValuesDiagSubcmdsCount = sizeof(kValuesDiagSubcmds) / sizeof(kValuesDiagSubcmds[0]);

const char* const kValuesDiagEnv[] = {"none", "duty", "burst"};
const size_t kValuesDiagEnvCount = sizeof(kValuesDiagEnv) / sizeof(kValuesDiagEnv[0]);

const char* const kValuesDiagSuite[] = {"freq", "duty", "burst", "move"};
const size_t kValuesDiagSuiteCount = sizeof(kValuesDiagSuite) / sizeof(kValuesDiagSuite[0]);

const char* const kValuesOverride[] = {"auto", "on", "off"};
const size_t kValuesOverrideCount = sizeof(kValuesOverride) / sizeof(kValuesOverride[0]);

const char* const kValuesButtons[] = {"1", "2", "3", "back", "next", "select"};
const size_t kValuesButtonsCount = sizeof(kValuesButtons) / sizeof(kValuesButtons[0]);

const char* const kValuesPatch[] = {
    "lead_square", "lead_pulse", "synth_bass", "pluck", "pad",
    "drum_kick", "drum_snare", "drum_hat_c", "drum_hat_o", "drum_tom",
};
const size_t kValuesPatchCount = sizeof(kValuesPatch) / sizeof(kValuesPatch[0]);

const char* const kValuesOscMode[] = {"pulse", "sweep", "noise"};
const size_t kValuesOscModeCount = sizeof(kValuesOscMode) / sizeof(kValuesOscMode[0]);

const char* const kValuesSmps[] = {"pfm", "pwm"};
const size_t kValuesSmpsCount = sizeof(kValuesSmps) / sizeof(kValuesSmps[0]);

const SubDirSpec kSubDirs[] = {
    {DirId::Root, "buttons", DirId::Buttons},
    {DirId::Root, "clock", DirId::Clock},
    {DirId::Root, "alarm", DirId::Alarm},
    {DirId::Root, "date", DirId::Date},
    {DirId::Root, "temperature", DirId::Temperature},
    {DirId::Root, "settings", DirId::Settings},
    {DirId::Root, "system", DirId::System},
    {DirId::Settings, "brightness", DirId::SettingsBrightness},
    {DirId::Settings, "button-sounds", DirId::SettingsButtonSounds},
    {DirId::Settings, "alarm", DirId::SettingsAlarm},
    {DirId::Settings, "nightmode", DirId::SettingsNightMode},
    {DirId::System, "sounds", DirId::SystemSounds},
    {DirId::SystemSounds, "synth", DirId::SystemSoundsSynth},
    {DirId::SystemSounds, "patch", DirId::SystemSoundsPatch},
    {DirId::SystemSounds, "midi", DirId::SystemSoundsMidi},
};
const size_t kSubDirCount = sizeof(kSubDirs) / sizeof(kSubDirs[0]);

const CommandSpec kCommands[] = {
    {DirId::Root, "watch", CompletionKind::None},
    {DirId::Root, "help", CompletionKind::None},
    {DirId::Buttons, "press", CompletionKind::Button},
    {DirId::Buttons, "longpress", CompletionKind::Button},
    {DirId::Buttons, "interactive", CompletionKind::None},
    {DirId::Clock, "get", CompletionKind::GetField},
    {DirId::Clock, "set", CompletionKind::SetFieldOrValue},
    {DirId::Alarm, "get", CompletionKind::GetField},
    {DirId::Alarm, "set", CompletionKind::SetFieldOrValue},
    {DirId::Alarm, "trigger", CompletionKind::None},
    {DirId::Date, "get", CompletionKind::GetField},
    {DirId::Date, "set", CompletionKind::SetFieldOrValue},
    {DirId::Temperature, "get", CompletionKind::GetField},
    {DirId::Temperature, "set", CompletionKind::SetFieldOrValue},
    {DirId::Settings, "get", CompletionKind::None},
    {DirId::Settings, "set", CompletionKind::None},
    {DirId::Settings, "export", CompletionKind::None},
    {DirId::Settings, "import", CompletionKind::None},
    {DirId::SettingsBrightness, "get", CompletionKind::GetField},
    {DirId::SettingsBrightness, "set", CompletionKind::SetFieldOrValue},
    {DirId::SettingsButtonSounds, "get", CompletionKind::GetField},
    {DirId::SettingsButtonSounds, "set", CompletionKind::SetFieldOrValue},
    {DirId::SettingsAlarm, "get", CompletionKind::GetField},
    {DirId::SettingsAlarm, "set", CompletionKind::SetFieldOrValue},
    {DirId::SettingsNightMode, "get", CompletionKind::GetField},
    {DirId::SettingsNightMode, "set", CompletionKind::SetFieldOrValue},
    {DirId::SettingsNightMode, "switch", CompletionKind::NightOverride},
    {DirId::System, "reboot", CompletionKind::None},
    {DirId::System, "version", CompletionKind::None},
    {DirId::System, "about", CompletionKind::None},
    {DirId::System, "stats", CompletionKind::None},
    {DirId::System, "smps", CompletionKind::SmpsMode},
    {DirId::SystemSounds, "list", CompletionKind::None},
    {DirId::SystemSounds, "play", CompletionKind::Sound},
    {DirId::SystemSounds, "stop", CompletionKind::None},
    {DirId::SystemSounds, "diag", CompletionKind::Diag},
    {DirId::SystemSoundsSynth, "get", CompletionKind::GetField},
    {DirId::SystemSoundsSynth, "set", CompletionKind::SetFieldOrValue},
    {DirId::SystemSoundsSynth, "play", CompletionKind::None},
    {DirId::SystemSoundsSynth, "stop", CompletionKind::None},
    {DirId::SystemSoundsPatch, "get", CompletionKind::GetField},
    {DirId::SystemSoundsPatch, "set", CompletionKind::SetFieldOrValue},
    {DirId::SystemSoundsPatch, "list", CompletionKind::None},
    {DirId::SystemSoundsPatch, "select", CompletionKind::Patch},
    {DirId::SystemSoundsPatch, "play", CompletionKind::Patch},
    {DirId::SystemSoundsPatch, "reset", CompletionKind::PatchReset},
    {DirId::SystemSoundsPatch, "stop", CompletionKind::None},
    {DirId::SystemSoundsMidi, "play", CompletionKind::None},
    {DirId::SystemSoundsMidi, "paste", CompletionKind::None},
    {DirId::SystemSoundsMidi, "stop", CompletionKind::None},
};
const size_t kCommandCount = sizeof(kCommands) / sizeof(kCommands[0]);

const FieldDescriptor kFields[] = {
    {DirId::Clock, "time", true, false, nullptr, 0, fmt_clock_time, set_clock_time},
    {DirId::Clock, "format", true, true, kValuesFormat, 3, fmt_clock_format, set_clock_format},
    {DirId::Clock, "hourly-bell", true, true, kValuesOnOff, 2, fmt_hourly_bell, set_hourly_bell},

    {DirId::Alarm, "enabled", true, true, kValuesOnOff, 2, fmt_alarm_enabled, set_alarm_enabled},
    {DirId::Alarm, "time", true, true, nullptr, 0, fmt_alarm_time, set_alarm_time},
    {DirId::Alarm, "sound", true, true, kValuesSound, kValuesSoundCount, fmt_sound_melody, set_sound_melody},
    {DirId::Alarm, "days", true, true, kValuesDays, 3, fmt_alarm_days, set_alarm_days},

    {DirId::Date, "date", true, false, nullptr, 0, fmt_date, set_date},
    {DirId::Date, "weekday", false, false, nullptr, 0, fmt_weekday, nullptr},

    {DirId::Temperature, "temperature", false, false, nullptr, 0, fmt_temperature, nullptr},
    {DirId::Temperature, "unit", true, true, kValuesTempUnit, 2, fmt_temp_unit, set_temp_unit},

    {DirId::SettingsBrightness, "mode", true, true, kValuesBrightMode, 2, fmt_bright_mode, set_bright_mode},
    {DirId::SettingsBrightness, "level", true, true, kValuesPercent, 10, fmt_bright_level, set_bright_level},

    {DirId::SettingsButtonSounds, "enabled", true, true, kValuesOnOff, 2, fmt_button_sounds, set_button_sounds},

    {DirId::SettingsAlarm, "volume", true, true, kValuesPercent, 10, fmt_sound_volume, set_sound_volume},
    {DirId::SettingsAlarm, "sound", true, true, kValuesSound, kValuesSoundCount, fmt_sound_melody, set_sound_melody},

    {DirId::SettingsNightMode, "enabled", true, true, kValuesOnOff, 2, fmt_night_enabled, set_night_enabled},
    {DirId::SettingsNightMode, "start", true, true, nullptr, 0, fmt_night_start, set_night_start},
    {DirId::SettingsNightMode, "end", true, true, nullptr, 0, fmt_night_end, set_night_end},
    {DirId::SettingsNightMode, "override", true, false, kValuesOverride, 3, fmt_night_override, set_night_override},
    {DirId::SettingsNightMode, "active", false, false, nullptr, 0, fmt_night_active, nullptr},

    {DirId::SystemSoundsSynth, "patch", true, false, kValuesPatch, kValuesPatchCount, fmt_synth_patch, set_synth_patch},
    {DirId::SystemSoundsSynth, "note-ms", true, false, nullptr, 0, fmt_synth_note_ms, set_synth_note_ms},
    {DirId::SystemSoundsSynth, "velocity", true, false, nullptr, 0, fmt_synth_velocity, set_synth_velocity},

    {DirId::SystemSoundsPatch, "active", true, false, kValuesPatch, kValuesPatchCount, fmt_synth_patch, set_synth_patch},
    {DirId::SystemSoundsPatch, "osc-mode", true, false, kValuesOscMode, kValuesOscModeCount, fmt_patch_osc_mode, set_patch_osc_mode},
    {DirId::SystemSoundsPatch, "priority", true, false, nullptr, 0, fmt_patch_priority, set_patch_priority},
    {DirId::SystemSoundsPatch, "sweep-start", true, false, nullptr, 0, fmt_patch_sweep_start, set_patch_sweep_start},
    {DirId::SystemSoundsPatch, "sweep-end", true, false, nullptr, 0, fmt_patch_sweep_end, set_patch_sweep_end},
    {DirId::SystemSoundsPatch, "sweep-ms", true, false, nullptr, 0, fmt_patch_sweep_ms, set_patch_sweep_ms},
    {DirId::SystemSoundsPatch, "scoop", true, false, nullptr, 0, fmt_patch_scoop, set_patch_scoop},
    {DirId::SystemSoundsPatch, "scoop-ms", true, false, nullptr, 0, fmt_patch_scoop_ms, set_patch_scoop_ms},
    {DirId::SystemSoundsPatch, "vib-depth", true, false, nullptr, 0, fmt_patch_vib_depth, set_patch_vib_depth},
    {DirId::SystemSoundsPatch, "vib-delay", true, false, nullptr, 0, fmt_patch_vib_delay, set_patch_vib_delay},
    {DirId::SystemSoundsPatch, "vib-period", true, false, nullptr, 0, fmt_patch_vib_period, set_patch_vib_period},
    {DirId::SystemSoundsPatch, "duty-start", true, false, nullptr, 0, fmt_patch_duty_start, set_patch_duty_start},
    {DirId::SystemSoundsPatch, "duty-sustain", true, false, nullptr, 0, fmt_patch_duty_sustain, set_patch_duty_sustain},
    {DirId::SystemSoundsPatch, "filter-ms", true, false, nullptr, 0, fmt_patch_filter_ms, set_patch_filter_ms},
    {DirId::SystemSoundsPatch, "shimmer-depth", true, false, nullptr, 0, fmt_patch_shimmer_depth, set_patch_shimmer_depth},
    {DirId::SystemSoundsPatch, "shimmer-ms", true, false, nullptr, 0, fmt_patch_shimmer_ms, set_patch_shimmer_ms},
    {DirId::SystemSoundsPatch, "attack", true, false, nullptr, 0, fmt_patch_attack, set_patch_attack},
    {DirId::SystemSoundsPatch, "decay", true, false, nullptr, 0, fmt_patch_decay, set_patch_decay},
    {DirId::SystemSoundsPatch, "sustain", true, false, nullptr, 0, fmt_patch_sustain, set_patch_sustain},
    {DirId::SystemSoundsPatch, "release", true, false, nullptr, 0, fmt_patch_release, set_patch_release},
    {DirId::SystemSoundsPatch, "max-dur", true, false, nullptr, 0, fmt_patch_max_dur, set_patch_max_dur},
    {DirId::SystemSoundsPatch, "freq-comp", true, false, kValuesOnOff, 2, fmt_patch_freq_comp, set_patch_freq_comp},
    {DirId::SystemSoundsPatch, "is-bass", true, false, kValuesOnOff, 2, fmt_patch_is_bass, set_patch_is_bass},
};
const size_t kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

const char* dir_path(DirId dir) {
    switch (dir) {
        case DirId::Root:
            return "";
        case DirId::Buttons:
            return "/buttons";
        case DirId::Clock:
            return "/clock";
        case DirId::Alarm:
            return "/alarm";
        case DirId::Date:
            return "/date";
        case DirId::Temperature:
            return "/temperature";
        case DirId::Settings:
            return "/settings";
        case DirId::SettingsBrightness:
            return "/settings/brightness";
        case DirId::SettingsButtonSounds:
            return "/settings/button-sounds";
        case DirId::SettingsAlarm:
            return "/settings/alarm";
        case DirId::SettingsNightMode:
            return "/settings/nightmode";
        case DirId::System:
            return "/system";
        case DirId::SystemSounds:
            return "/system/sounds";
        case DirId::SystemSoundsSynth:
            return "/system/sounds/synth";
        case DirId::SystemSoundsPatch:
            return "/system/sounds/patch";
        case DirId::SystemSoundsMidi:
            return "/system/sounds/midi";
    }
    return "";
}

DirId parent_dir(DirId dir) {
    switch (dir) {
        case DirId::SettingsBrightness:
        case DirId::SettingsButtonSounds:
        case DirId::SettingsAlarm:
        case DirId::SettingsNightMode:
            return DirId::Settings;
        case DirId::SystemSounds:
            return DirId::System;
        case DirId::SystemSoundsSynth:
        case DirId::SystemSoundsPatch:
        case DirId::SystemSoundsMidi:
            return DirId::SystemSounds;
        default:
            return DirId::Root;
    }
}

PathWalkResult walk_path_tokens(DirId start_dir, const TokenStream& tokens, size_t max_tokens) {
    PathWalkResult res{start_dir, 0};
    const size_t limit = (max_tokens < tokens.count) ? max_tokens : tokens.count;

    while (res.next_token < limit) {
        const std::string_view tok = tokens.items[res.next_token];
        if (tok == "..") {
            res.dir = parent_dir(res.dir);
            ++res.next_token;
            continue;
        }
        if (tok == "/") {
            res.dir = DirId::Root;
            ++res.next_token;
            continue;
        }
        const ResolvedEntry e = resolve_dir_entry(res.dir, tok, false);
        if (e.ambiguous || e.kind != EntryKind::SubDir) {
            break;
        }
        res.dir = e.subdir_target;
        ++res.next_token;
    }
    return res;
}

ResolvedEntry resolve_dir_entry(DirId dir, std::string_view token, bool include_fields) {
    ResolvedEntry result{};
    int matches = 0;

    auto consider = [&](EntryKind kind, const char* name, DirId target, CompletionKind comp) -> bool {
        if (domain::eq_ci(name, token)) {
            result = {kind, name, target, comp, false};
            return true;
        }
        if (domain::starts_with_ci(name, token)) {
            result = {kind, name, target, comp, false};
            ++matches;
        }
        return false;
    };

    for (const auto& sd : kSubDirs) {
        if (sd.parent == dir && consider(EntryKind::SubDir, sd.name, sd.target, CompletionKind::None)) {
            return result;
        }
    }
    for (const auto& cmd : kCommands) {
        if (cmd.dir == dir && consider(EntryKind::Command, cmd.name, dir, cmd.completion)) {
            return result;
        }
    }
    if (include_fields) {
        for (const auto& f : kFields) {
            if (f.dir == dir && consider(EntryKind::Field, f.name, dir, CompletionKind::None)) {
                return result;
            }
        }
    }

    if (matches == 0) {
        return {};
    }
    if (matches > 1) {
        result.ambiguous = true;
    }
    return result;
}

const FieldDescriptor* resolve_field(DirId dir,
                                     std::string_view token,
                                     bool writable_only,
                                     bool& ambiguous) {
    ambiguous = false;
    const FieldDescriptor* matched = nullptr;
    int matches = 0;

    for (const auto& f : kFields) {
        if (f.dir != dir || (writable_only && !f.writable)) {
            continue;
        }
        if (domain::eq_ci(f.name, token)) {
            return &f;
        }
        if (domain::starts_with_ci(f.name, token)) {
            matched = &f;
            ++matches;
        }
    }
    if (matches > 1) {
        ambiguous = true;
        return nullptr;
    }
    return matched;
}

bool parse_melody_id(std::string_view s, uint8_t& out) {
    int matches = 0;
    uint8_t matched_idx = 0;
    for (uint8_t i = 0; i < services::SoundService::kMelodyCount; ++i) {
        const char* name = services::SoundService::melody_name(i);
        if (domain::eq_ci(s, name)) {
            out = i;
            return true;
        }
        if (domain::starts_with_ci(name, s)) {
            ++matches;
            matched_idx = i;
        }
    }
    if (matches == 1) {
        out = matched_idx;
        return true;
    }
    uint16_t idx_1_based = 0;
    if (domain::parse_u16_range(s, 1, static_cast<uint16_t>(services::SoundService::kMelodyCount), idx_1_based)) {
        out = static_cast<uint8_t>(idx_1_based - 1);
        return true;
    }
    return false;
}

bool parse_button_id(std::string_view s, drivers::Button& out) {
    if (domain::eq_ci(s, "1") || domain::starts_with_ci("back", s) || domain::starts_with_ci("cancel", s)) {
        out = drivers::Button::Back;
        return true;
    }
    if (domain::eq_ci(s, "2") || domain::starts_with_ci("next", s)) {
        out = drivers::Button::Next;
        return true;
    }
    if (domain::eq_ci(s, "3") || domain::starts_with_ci("select", s) || domain::starts_with_ci("save", s)) {
        out = drivers::Button::Select;
        return true;
    }
    return false;
}

bool parse_night_override(std::string_view val, services::NightOverride& out) {
    if (domain::starts_with_ci("auto", val)) {
        out = services::NightOverride::Auto;
        return true;
    }
    bool b = false;
    if (!domain::parse_bool(val, b)) {
        return false;
    }
    out = b ? services::NightOverride::ForceOn : services::NightOverride::ForceOff;
    return true;
}

void execute_get(const CliServices& services,
                 DirId dir,
                 const std::string_view* args,
                 size_t argc,
                 CliWriter& out) {
    if (dir == DirId::Settings && argc == 0) {
        constexpr std::array<DirId, 4> kSettingSubdirs = {
            DirId::SettingsBrightness,
            DirId::SettingsButtonSounds,
            DirId::SettingsAlarm,
            DirId::SettingsNightMode,
        };
        for (DirId sd : kSettingSubdirs) {
            out.fmt("[%s] ", dir_path(sd));
            execute_get(services, sd, nullptr, 0, out);
        }
        return;
    }

    if (argc == 0) {
        bool first = true;
        for (const auto& f : kFields) {
            if (f.dir != dir) {
                continue;
            }
            if (!first) {
                out.write(" ");
            }
            out.fmt("%s=", f.name);
            f.format(services, out, false);
            first = false;
        }
        out.write("\r\n");
        return;
    }

    bool amb = false;
    const FieldDescriptor* f = resolve_field(dir, args[0], false, amb);
    if (amb) {
        out.fmt("Ambiguous field '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
        return;
    }
    if (f == nullptr) {
        out.fmt("Unknown field '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
        return;
    }
    out.fmt("%s=", f->name);
    f->format(services, out, false);
    out.write("\r\n");
}

bool execute_set(CliServices& services,
                 DirId dir,
                 const std::string_view* args,
                 size_t argc,
                 CliWriter& out) {
    if (argc == 0) {
        out.write("Usage: set <field>=<value>\r\n");
        return false;
    }

    CliMutationContext ctx{services, {}, false};
    if (!services.clock.get_time(ctx.dt)) {
        ctx.dt = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }

    size_t i = 0;
    while (i < argc) {
        if (args[i] == "=") {
            ++i;
            continue;
        }

        bool amb = false;
        const FieldDescriptor* f = resolve_field(dir, args[i], true, amb);
        if (amb) {
            out.fmt("Ambiguous field '%.*s'\r\n", static_cast<int>(args[i].size()), args[i].data());
            return false;
        }

        if (f != nullptr) {
            ++i;
            if (i < argc && args[i] == "=") {
                ++i;
            }
            if (i >= argc) {
                out.fmt("Missing value for field '%s'\r\n", f->name);
                return false;
            }
            if (!f->parse_and_set(ctx, args[i], out)) {
                return false;
            }
            ++i;
            continue;
        }

        const std::string_view val = args[i++];
        const char* pos_field = resolve_positional_field(dir, val, services);
        if (pos_field == nullptr) {
            out.fmt("Unknown field '%.*s'\r\n", static_cast<int>(val.size()), val.data());
            return false;
        }
        const FieldDescriptor* pf = resolve_field(dir, pos_field, true, amb);
        if (pf == nullptr || !pf->parse_and_set(ctx, val, out)) {
            return false;
        }
    }

    if (ctx.time_changed) {
        services.clock.set_time(ctx.dt);
    }
    return true;
}

void export_config(const CliServices& services, CliWriter& out) {
    constexpr std::array<DirId, 7> kExportDirs = {
        DirId::Clock,
        DirId::Alarm,
        DirId::Temperature,
        DirId::SettingsBrightness,
        DirId::SettingsButtonSounds,
        DirId::SettingsAlarm,
        DirId::SettingsNightMode,
    };

    out.write("# GreenClock configuration export (v2)\r\n");
    for (DirId dir : kExportDirs) {
        if (parent_dir(dir) == DirId::Settings) {
            for (const auto& sd : kSubDirs) {
                if (sd.target == dir) {
                    out.fmt("/settings %s set", sd.name);
                    break;
                }
            }
        } else {
            out.fmt("%s set", dir_path(dir));
        }
        for (const auto& f : kFields) {
            if (f.dir == dir && f.exportable) {
                out.fmt(" %s=", f.name);
                f.format(services, out, true);
            }
        }
        out.write("\r\n");
    }
}

void print_dir_help(DirId dir, CliWriter& out) {
    out.fmt("Context: %s\r\n", dir == DirId::Root ? "/" : dir_path(dir));
    for (const auto& sd : kSubDirs) {
        if (sd.parent == dir) {
            out.fmt("  %-16s (dir)\r\n", sd.name);
        }
    }
    for (const auto& cmd : kCommands) {
        if (cmd.dir == dir) {
            out.fmt("  %-16s (cmd)\r\n", cmd.name);
        }
    }
    for (const auto& f : kFields) {
        if (f.dir == dir) {
            out.fmt("  %-16s (%s)\r\n", f.name, f.writable ? "field rw" : "field ro");
        }
    }
}

}  // namespace cli
