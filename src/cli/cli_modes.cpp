#include "cli/cli_modes.hpp"

#include "cli/cli_schema.hpp"
#include "cli/sound_lab.hpp"
#include "domain/string_utils.hpp"
#include "domain/temperature.hpp"
#include "services/sound/sound_diagnostics.hpp"
#include "services/sound/synth_patch.hpp"
#include "services/tty_cli.hpp"

namespace cli {

namespace {

using DiagHandler = void (*)(const std::string_view*, size_t, uint64_t, CliServices&, services::SoundDiagnostics&, CliWriter&);

void diag_dc(const std::string_view* args,
             size_t argc,
             uint64_t now_us,
             CliServices&,
             services::SoundDiagnostics& diag,
             CliWriter& out) {
    uint16_t ms = 0;
    if (argc < 1 || !domain::parse_u16_range(args[0], 1, 5000, ms)) {
        out.write("Usage: diag dc <1..5000 ms>\r\n");
        return;
    }
    diag.dc(ms, now_us);
    out.fmt("Diag DC high: %u ms\r\n", ms);
}

void diag_tone(const std::string_view* args,
               size_t argc,
               uint64_t now_us,
               CliServices&,
               services::SoundDiagnostics& diag,
               CliWriter& out) {
    uint16_t freq = 0, duty = 0, ms = 0;
    if (argc < 3 ||
        !domain::parse_u16_range(args[0], 200, 50000, freq) ||
        !domain::parse_u16_range(args[1], 1, 100, duty) ||
        !domain::parse_u16_range(args[2], 1, 5000, ms)) {
        out.write("Usage: diag tone <200..50000 hz> <1..100 pct> <1..5000 ms>\r\n");
        return;
    }
    diag.tone(freq, static_cast<uint8_t>(duty), ms, now_us);
    out.fmt("Diag tone: %u Hz @ %u%% for %u ms\r\n", freq, duty, ms);
}

void diag_burst(const std::string_view* args,
                size_t argc,
                uint64_t now_us,
                CliServices&,
                services::SoundDiagnostics& diag,
                CliWriter& out) {
    uint16_t freq = 0, duty = 0, on_ms = 0, off_ms = 0, count = 0;
    if (argc < 5 ||
        !domain::parse_u16_range(args[0], 200, 50000, freq) ||
        !domain::parse_u16_range(args[1], 1, 100, duty) ||
        !domain::parse_u16_range(args[2], 1, 2000, on_ms) ||
        !domain::parse_u16_range(args[3], 0, 2000, off_ms) ||
        !domain::parse_u16_range(args[4], 1, 8, count)) {
        out.write("Usage: diag burst <freq_hz> <duty_pct> <on_ms> <off_ms> <1..8>\r\n");
        return;
    }
    diag.burst(freq, static_cast<uint8_t>(duty), on_ms, off_ms, static_cast<uint8_t>(count), now_us);
    out.fmt("Diag burst: %u Hz @ %u%% (%u ms on / %u ms off x%u)\r\n", freq, duty, on_ms, off_ms, count);
}

void diag_sweep(const std::string_view* args,
                size_t argc,
                uint64_t now_us,
                CliServices&,
                services::SoundDiagnostics& diag,
                CliWriter& out) {
    uint16_t start_hz = 0, end_hz = 0, duty = 0, ms = 0;
    if (argc < 4 ||
        !domain::parse_u16_range(args[0], 200, 50000, start_hz) ||
        !domain::parse_u16_range(args[1], 200, 50000, end_hz) ||
        !domain::parse_u16_range(args[2], 1, 100, duty) ||
        !domain::parse_u16_range(args[3], 1, 5000, ms)) {
        out.write("Usage: diag sweep <start_hz> <end_hz> <duty_pct> <ms>\r\n");
        return;
    }
    diag.sweep(start_hz, end_hz, static_cast<uint8_t>(duty), ms, now_us);
    out.fmt("Diag sweep: %u -> %u Hz @ %u%% over %u ms\r\n", start_hz, end_hz, duty, ms);
}

void diag_env(const std::string_view* args,
              size_t argc,
              uint64_t,
              CliServices& s,
              services::SoundDiagnostics&,
              CliWriter& out) {
    if (argc < 1) {
        out.write("Usage: diag env <none|duty|burst>\r\n");
        return;
    }
    if (domain::eq_ci(args[0], "none")) {
        s.sound.set_envelope_mode(services::EnvelopeMode::None);
    } else if (domain::eq_ci(args[0], "duty")) {
        s.sound.set_envelope_mode(services::EnvelopeMode::DutyRamp);
    } else if (domain::eq_ci(args[0], "burst")) {
        s.sound.set_envelope_mode(services::EnvelopeMode::BurstGate);
    } else {
        out.fmt("Invalid envelope mode '%.*s' (use none|duty|burst)\r\n",
                static_cast<int>(args[0].size()), args[0].data());
        return;
    }
    out.fmt("Envelope mode set to %.*s\r\n", static_cast<int>(args[0].size()), args[0].data());
}

void diag_suite(const std::string_view* args,
                size_t argc,
                uint64_t now_us,
                CliServices&,
                services::SoundDiagnostics& diag,
                CliWriter& out) {
    if (argc < 1) {
        out.write("Usage: diag suite <freq|duty|burst|move>\r\n");
        return;
    }
    if (!diag.suite(args[0], now_us)) {
        out.write("Usage: diag suite <freq|duty|burst|move>\r\n");
        return;
    }
    if (domain::eq_ci(args[0], "freq")) {
        out.write("Diag suite freq: 1600..3000 Hz (200 Hz steps, 80ms @ 50%)\r\n");
    } else if (domain::eq_ci(args[0], "duty")) {
        out.write("Diag suite duty: 50,40,30,25,20,15,10,5% @ 2400 Hz (120ms)\r\n");
    } else if (domain::eq_ci(args[0], "burst")) {
        out.write("Diag suite burst: 20/40, 40/80, 80/120 ms @ 2400 Hz (50%)\r\n");
    } else {
        out.write("Diag suite move: const 2400, up 2000->2500, down 2500->2000, alt 2150/2450\r\n");
    }
}

struct DiagEntry {
    const char* name;
    DiagHandler handler;
};

constexpr DiagEntry kDiagTable[] = {
    {"dc", diag_dc},
    {"tone", diag_tone},
    {"burst", diag_burst},
    {"sweep", diag_sweep},
    {"env", diag_env},
    {"suite", diag_suite},
};

void handle_diag(const std::string_view* args,
                 size_t argc,
                 uint64_t now_us,
                 CliServices& services,
                 services::SoundDiagnostics& diag,
                 CliWriter& out) {
    if (argc < 1) {
        out.write(
            "Usage:\r\n"
            "  diag dc <ms>\r\n"
            "  diag tone <freq_hz> <duty_pct> <ms>\r\n"
            "  diag burst <freq_hz> <duty_pct> <on_ms> <off_ms> <count>\r\n"
            "  diag sweep <start_hz> <end_hz> <duty_pct> <ms>\r\n"
            "  diag env <none|duty|burst>\r\n"
            "  diag suite <freq|duty|burst|move>\r\n");
        return;
    }
    for (const auto& entry : kDiagTable) {
        if (domain::eq_ci(args[0], entry.name)) {
            entry.handler(args + 1, argc - 1, now_us, services, diag, out);
            return;
        }
    }
    out.fmt("Unknown diag subcommand '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
}

}  // namespace

void inject_button_sequence(CliServices& services, drivers::Button btn, bool long_press, uint64_t now_us) {
    if (services.inject_button == nullptr) {
        return;
    }
    services.inject_button(services.inject_user_data, {btn, drivers::ButtonEventType::Press, now_us});
    if (long_press) {
        services.inject_button(services.inject_user_data, {btn, drivers::ButtonEventType::LongPress, now_us});
        services.inject_button(services.inject_user_data, {btn, drivers::ButtonEventType::Release, now_us});
    } else {
        services.inject_button(services.inject_user_data, {btn, drivers::ButtonEventType::Release, now_us});
        services.inject_button(services.inject_user_data, {btn, drivers::ButtonEventType::Click, now_us});
    }
}

bool handle_interactive_char(int ch, uint64_t now_us, CliServices& services, CliWriter& out) {
    if (ch == 'q' || ch == 'Q' || ch == 0x03) {
        out.write("\r\nExited interactive button mode.\r\n");
        return false;
    }
    switch (ch) {
        case '1':
            inject_button_sequence(services, drivers::Button::Back, false, now_us);
            break;
        case '2':
            inject_button_sequence(services, drivers::Button::Next, false, now_us);
            break;
        case '3':
            inject_button_sequence(services, drivers::Button::Select, false, now_us);
            break;
        case '!':
            inject_button_sequence(services, drivers::Button::Back, true, now_us);
            break;
        case '@':
            inject_button_sequence(services, drivers::Button::Next, true, now_us);
            break;
        case '#':
            inject_button_sequence(services, drivers::Button::Select, true, now_us);
            break;
        default:
            break;
    }
    return true;
}

void print_watch_line(const CliServices& services, CliWriter& out) {
    drivers::DateTime dt{};
    const bool valid = services.clock.get_time(dt);
    float temp_c = 0.0f;
    const bool temp_ok = services.clock.get_temperature_c(temp_c);
    const domain::TempUnit unit = services.config.temp_unit;

    out.fmt("%04d-%02d-%02d %02d:%02d:%02d | Temp: ",
            valid ? dt.year : 0, valid ? dt.month : 0, valid ? dt.day : 0,
            valid ? dt.hour : 0, valid ? dt.minute : 0, valid ? dt.second : 0);
    if (temp_ok) {
        out.fmt("%.2f %c",
                static_cast<double>(domain::convert_temperature(temp_c, unit)),
                domain::temp_unit_char(unit));
    } else {
        out.write("ERR");
    }
    out.fmt(" | Bright: %u (%s) | Night: %s | Alarm: %s (%02u:%02u)\r\n",
            services.brightness.current_level(),
            services.config.brightness_mode == domain::BrightnessMode::Auto ? "Auto" : "Manual",
            services.night_mode.is_active() ? "ON" : "OFF",
            services.config.alarm0.enabled ? "ON" : "OFF",
            services.config.alarm0.hour,
            services.config.alarm0.minute);
}

CliMode cmd_buttons(std::string_view cmd,
                    const std::string_view* args,
                    size_t argc,
                    uint64_t now_us,
                    CliServices& services,
                    CliWriter& out) {
    if (domain::eq_ci(cmd, "interactive")) {
        out.write("Interactive mode: 1/2/3=Click (Back/Next/Select), !/@/#=LongPress, q=Exit\r\n");
        return CliMode::InteractiveButtons;
    }
    if (argc < 1) {
        out.write("Missing button (1=Back, 2=Next, 3=Select)\r\n");
        return CliMode::Command;
    }
    drivers::Button btn{};
    if (!parse_button_id(args[0], btn)) {
        out.fmt("Invalid button '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
        return CliMode::Command;
    }
    inject_button_sequence(services, btn, domain::eq_ci(cmd, "longpress"), now_us);
    return CliMode::Command;
}

void cmd_sounds_action(std::string_view cmd,
                       const std::string_view* args,
                       size_t argc,
                       uint64_t now_us,
                       CliServices& services,
                       services::SoundDiagnostics& diag,
                       CliWriter& out) {
    if (domain::eq_ci(cmd, "list")) {
        for (uint8_t i = 0; i < services::SoundService::kMelodyCount; ++i) {
            out.fmt("  %u: %s\r\n",
                    static_cast<unsigned>(i + 1u),
                    services::SoundService::melody_name(i));
        }
        return;
    }
    if (domain::eq_ci(cmd, "play")) {
        if (argc < 1) {
            out.write("Usage: play <1..8|name>\r\n");
            return;
        }
        uint8_t mel = 0;
        if (!parse_melody_id(args[0], mel)) {
            out.fmt("Invalid sound '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
            return;
        }
        services.sound.play_melody_preview(mel, now_us);
        const char* env_str = "duty";
        if (services.sound.envelope_mode() == services::EnvelopeMode::None) {
            env_str = "none";
        } else if (services.sound.envelope_mode() == services::EnvelopeMode::BurstGate) {
            env_str = "burst";
        }
        out.fmt("Playing %u: %s (vol=%u%%, env=%s)\r\n",
                static_cast<unsigned>(mel + 1u),
                services::SoundService::melody_name(mel),
                static_cast<unsigned>(services.sound.volume_percent()),
                env_str);
        return;
    }
    if (domain::eq_ci(cmd, "stop")) {
        services.sound.stop_all();
        out.write("Sound stopped.\r\n");
        return;
    }
    if (domain::eq_ci(cmd, "diag")) {
        handle_diag(args, argc, now_us, services, diag, out);
    }
}

void cmd_synth_action(std::string_view cmd,
                      const std::string_view* args,
                      size_t argc,
                      uint64_t now_us,
                      CliServices& services,
                      CliWriter& out) {
    if (domain::eq_ci(cmd, "stop")) {
        services.sound.stop_all();
        out.write("Sound stopped.\r\n");
        return;
    }
    if (domain::eq_ci(cmd, "play")) {
        if (services.sound_lab == nullptr) {
            out.write("Sound lab unavailable.\r\n");
            return;
        }
        services.sound_lab->play_note_tokens(args, argc, now_us, services.sound, out);
    }
}

void cmd_patch_action(std::string_view cmd,
                      const std::string_view* args,
                      size_t argc,
                      uint64_t now_us,
                      CliServices& services,
                      CliWriter& out) {
    if (services.sound_lab == nullptr) {
        out.write("Sound lab unavailable.\r\n");
        return;
    }

    if (domain::eq_ci(cmd, "list")) {
        const services::PatchId active = services.sound_lab->active_patch();
        for (size_t i = 0; i < services::kPatchCount; ++i) {
            const auto id = static_cast<services::PatchId>(i);
            const auto& p = services::get_synth_patch(id);
            out.fmt("  %c %u: %-12s (%s)\r\n",
                    (id == active) ? '*' : ' ',
                    static_cast<unsigned>(i),
                    p.name,
                    services::osc_mode_name(p.osc_mode));
        }
        return;
    }

    if (domain::eq_ci(cmd, "select")) {
        if (argc < 1) {
            out.write("Usage: select <0..9|name>\r\n");
            return;
        }
        services::PatchId id{};
        if (!services::parse_patch_id(args[0], id)) {
            out.fmt("Invalid patch '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
            return;
        }
        services.sound_lab->set_active_patch(id);
        out.fmt("Active patch: %s\r\n", services::get_synth_patch(id).name);
        return;
    }

    if (domain::eq_ci(cmd, "play")) {
        services::PatchId target = services.sound_lab->active_patch();
        if (argc >= 1 && !services::parse_patch_id(args[0], target)) {
            out.fmt("Invalid patch '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
            return;
        }
        services.sound_lab->play_patch_audition(target, now_us, services.sound);
        out.fmt("Auditioning patch '%s'.\r\n", services::get_synth_patch(target).name);
        return;
    }

    if (domain::eq_ci(cmd, "reset")) {
        if (argc >= 1 && domain::eq_ci(args[0], "all")) {
            services::reset_all_synth_patches();
            out.fmt("Reset all %u patches to factory defaults.\r\n",
                    static_cast<unsigned>(services::kPatchCount));
            return;
        }
        services::PatchId target = services.sound_lab->active_patch();
        if (argc >= 1 && !services::parse_patch_id(args[0], target)) {
            out.fmt("Invalid patch '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
            return;
        }
        services::reset_synth_patch(target);
        out.fmt("Reset patch '%s' to factory defaults.\r\n", services::get_synth_patch(target).name);
        return;
    }

    if (domain::eq_ci(cmd, "stop")) {
        services.sound.stop_all();
        out.write("Sound stopped.\r\n");
    }
}

CliMode cmd_midi_action(std::string_view cmd,
                        const std::string_view* args,
                        size_t argc,
                        uint64_t now_us,
                        CliServices& services,
                        CliWriter& out) {
    if (domain::eq_ci(cmd, "stop")) {
        services.sound.stop_all();
        out.write("Sound stopped.\r\n");
        return CliMode::Command;
    }
    if (services.sound_lab == nullptr) {
        out.write("Sound lab unavailable.\r\n");
        return CliMode::Command;
    }
    if (domain::eq_ci(cmd, "paste") || (domain::eq_ci(cmd, "play") && argc == 0)) {
        services.sound_lab->begin_midi_load();
        out.write("Paste MIDI hex bytes (empty line or '.' to play, Ctrl-C to cancel):\r\n");
        return CliMode::MidiHexPaste;
    }
    if (domain::eq_ci(cmd, "play")) {
        services.sound_lab->play_midi_inline_tokens(args, argc, now_us, services.sound, out);
    }
    return CliMode::Command;
}

void cmd_nightmode_switch(const std::string_view* args,
                          size_t argc,
                          CliServices& services,
                          CliWriter& out) {
    if (argc < 1) {
        out.write("Usage: switch <on|off|auto>\r\n");
        return;
    }
    services::NightOverride ov{};
    if (!parse_night_override(args[0], ov)) {
        out.fmt("Invalid switch mode '%.*s'\r\n", static_cast<int>(args[0].size()), args[0].data());
        return;
    }
    services.night_mode.set_override(ov);
    if (services.on_ui_changed != nullptr) {
        services.on_ui_changed(services.ui_user_data);
    }
}

void cmd_system(std::string_view cmd,
                const std::string_view* args,
                size_t argc,
                const CliServices& services,
                CliWriter& out) {
    if (domain::eq_ci(cmd, "about")) {
        out.write("Waveshare Pico-Clock-Green Firmware (RP2040, C++17 cooperative runtime)\r\n");
    } else if (domain::eq_ci(cmd, "version")) {
        out.fmt("%s v%s (%s %s)\r\n", services.firmware_name, services.firmware_version, __DATE__, __TIME__);
    } else if (domain::eq_ci(cmd, "stats")) {
        RuntimeStats stats{};
        if (services.get_runtime_stats == nullptr ||
            !services.get_runtime_stats(services.stats_user_data, stats)) {
            out.fmt("night_blanked=%s brightness=%u sound=%s\r\n",
                    services.night_mode.is_screen_blanked() ? "yes" : "no",
                    static_cast<unsigned>(services.brightness.current_level()),
                    services.sound.is_playing() ? "on" : "off");
            return;
        }
        out.fmt("loop_1m=%lu.%02lu Hz (window=%lus)\r\n",
                static_cast<unsigned long>(stats.avg_1m_millihz / 1000u),
                static_cast<unsigned long>((stats.avg_1m_millihz % 1000u) / 10u),
                static_cast<unsigned long>(stats.window_seconds));
        out.fmt("loop_1s=%lu.%02lu Hz total_ticks=%lu\r\n",
                static_cast<unsigned long>(stats.recent_1s_millihz / 1000u),
                static_cast<unsigned long>((stats.recent_1s_millihz % 1000u) / 10u),
                static_cast<unsigned long>(stats.total_ticks));
        out.fmt("scan=%s brightness=%u night_blanked=%s\r\n",
                stats.scan_running ? "on" : "off",
                static_cast<unsigned>(stats.brightness),
                stats.night_blanked ? "yes" : "no");
        out.fmt("sound=%s buttons=%s usb=%s smps=%s next_sleep=%luus\r\n",
                stats.sound_playing ? "on" : "off",
                stats.buttons_active ? "active" : "idle",
                stats.usb_connected ? "yes" : "no",
                stats.smps_pwm ? "pwm" : "pfm",
                static_cast<unsigned long>(stats.next_sleep_us));
    } else if (domain::eq_ci(cmd, "smps")) {
        if (argc == 0) {
            RuntimeStats stats{};
            if (services.get_runtime_stats != nullptr &&
                services.get_runtime_stats(services.stats_user_data, stats)) {
                out.fmt("smps=%s (usage: smps <pfm|pwm>)\r\n", stats.smps_pwm ? "pwm" : "pfm");
            } else {
                out.write("Usage: smps <pfm|pwm>\r\n");
            }
            return;
        }
        if (services.set_smps_pwm_mode == nullptr) {
            out.write("SMPS control unavailable.\r\n");
            return;
        }
        bool pwm = false;
        if (domain::starts_with_ci("pwm", args[0])) {
            pwm = true;
        } else if (domain::starts_with_ci("pfm", args[0])) {
            pwm = false;
        } else {
            out.fmt("Invalid SMPS mode '%.*s' (use pfm or pwm)\r\n",
                    static_cast<int>(args[0].size()),
                    args[0].data());
            return;
        }
        services.set_smps_pwm_mode(services.smps_user_data, pwm);
        out.fmt("SMPS mode: %s\r\n", pwm ? "pwm" : "pfm");
    } else if (domain::eq_ci(cmd, "reboot")) {
        out.write("Rebooting...\r\n");
        services.io.reboot();
    }
}

}  // namespace cli
