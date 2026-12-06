#include <cassert>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "drivers/button_state_machine.hpp"
#include "drivers/light_sensor.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "fakes/in_memory_rtc.hpp"
#include "fakes/memory_config_store.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/config_service.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"
#include "services/tty_cli.hpp"

namespace {

class MockPiezo final : public drivers::IPiezoDriver {
public:
    void set_tone(uint32_t freq_hz, uint8_t duty_pct) override {
        active = true;
        last_freq = freq_hz;
        last_duty = duty_pct;
    }
    void silence() override { active = false; }
    bool active = false;
    uint32_t last_freq = 0;
    uint8_t last_duty = 0;
};

class MockLightSensor final : public drivers::ILightSensor {
public:
    bool read_raw(uint16_t& value) override {
        value = 1500;
        return true;
    }
};

class MockTtyIo final : public services::ITtyIo {
public:
    void push_input(const std::string& s) {
        for (char c : s) {
            rx.push_back(c);
        }
    }
    int read_char() override {
        if (rx.empty()) {
            return -1;
        }
        const char c = rx.front();
        rx.pop_front();
        return static_cast<unsigned char>(c);
    }
    void write_str(const char* text) override { tx += text; }
    void reboot() override { rebooted = true; }

    std::deque<char> rx;
    std::string tx;
    bool rebooted = false;
};

struct Harness {
    MockTtyIo io;
    tests::InMemoryRtc rtc;
    services::ClockService clock{rtc};
    MockPiezo piezo;
    services::SoundService sound{piezo};
    services::AlarmService alarm{sound};
    MockLightSensor ldr;
    services::BrightnessService brightness{ldr};
    services::NightModeService night_mode;
    tests::MemoryConfigStore config_store;
    services::ConfigService config_service{config_store};
    services::AppConfig config{};
    services::SettingsCoordinator settings{brightness, sound, alarm, night_mode, config_service, config};
    std::vector<drivers::ButtonEvent> injected_events;
    bool ui_dirty = false;

    static void on_inject(void* ud, const drivers::ButtonEvent& ev) {
        static_cast<Harness*>(ud)->injected_events.push_back(ev);
    }
    static void on_dirty(void* ud) {
        static_cast<Harness*>(ud)->ui_dirty = true;
    }

    services::TtyCli make_cli() {
        clock.init(0);
        settings.apply();
        return services::TtyCli({
            io,
            clock,
            alarm,
            brightness,
            sound,
            night_mode,
            settings,
            config,
            &on_inject,
            this,
            &on_dirty,
            this,
            "pico_clock_green",
            "0.1.0",
        });
    }
};

void test_commands_and_export_import() {
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("/clock set time=18:45:10 format=12 hourly-bell=on", 100);
    assert(h.config.time_format == services::TimeFormat::Hour12);
    assert(h.config.hourly_chime_enabled);

    drivers::DateTime dt{};
    assert(h.clock.get_time(dt));
    assert(dt.hour == 18 && dt.minute == 45 && dt.second == 10);

    cli.execute_line("/alarm set enabled=on time=07:15 sound=3 days=weekdays", 200);
    assert(h.config.alarm0.enabled);
    assert(h.config.alarm0.hour == 7 && h.config.alarm0.minute == 15);
    assert(h.config.alarm_melody_index == 2);
    assert(h.config.alarm0.weekday_mask == 0x1F);

    // Unified get <field> and set <field> = <value>
    cli.execute_line("settings brightness set mode = manual level = 70", 300);
    assert(h.config.brightness_mode == services::BrightnessMode::Manual);
    assert(h.config.brightness_percent == 70);

    h.io.tx.clear();
    cli.execute_line("settings brightness get mode", 310);
    assert(h.io.tx == "mode=manual\r\n");

    cli.execute_line("settings brightness set mode = auto", 320);
    assert(h.config.brightness_mode == services::BrightnessMode::Auto);

    h.io.tx.clear();
    cli.execute_line("settings brightness get mode", 330);
    assert(h.io.tx == "mode=auto\r\n");

    cli.execute_line("/settings nightmode set enabled=on start=22:30 end=06:30", 400);
    assert(h.config.night_mode.enabled);
    assert(h.config.night_mode.start_hour == 22 && h.config.night_mode.start_minute == 30);

    cli.execute_line("/settings nightmode switch on", 450);
    assert(h.night_mode.override_mode() == services::NightOverride::ForceOn);

    // Export and re-import into a fresh harness
    h.io.tx.clear();
    cli.execute_line("/settings export", 500);
    const std::string exported = h.io.tx;
    assert(exported.find("/alarm set enabled=on time=07:15 sound=3 days=weekdays") != std::string::npos);
    assert(exported.find("/settings alarm set volume=") != std::string::npos);

    Harness h2;
    auto cli2 = h2.make_cli();
    h2.io.push_input("/settings import\n" + exported + "\n");
    cli2.process(600);
    assert(h2.config.alarm0.enabled);
    assert(h2.config.alarm0.hour == 7 && h2.config.alarm0.minute == 15);
    assert(h2.config.alarm_melody_index == 2);
    assert(h2.config.brightness_mode == services::BrightnessMode::Auto);
    assert(h2.config.brightness_percent == 70);
    assert(h2.config.night_mode.enabled);
}

void test_directory_navigation_and_partial_commands() {
    Harness h;
    auto cli = h.make_cli();

    assert(cli.current_dir() == services::TtyCli::DirId::Root);

    // Non-leaf command changes directory
    cli.execute_line("settings", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::Settings);

    cli.execute_line("bri", 110);
    assert(cli.current_dir() == services::TtyCli::DirId::SettingsBrightness);

    // Execute relative command inside /settings/brightness using partial prefixes
    cli.execute_line("s m = m l = 90", 120);
    assert(h.config.brightness_mode == services::BrightnessMode::Manual);
    assert(h.config.brightness_percent == 90);

    // '..' moves up to /settings; '/' moves to root
    cli.execute_line("..", 130);
    assert(cli.current_dir() == services::TtyCli::DirId::Settings);

    cli.execute_line("/", 140);
    assert(cli.current_dir() == services::TtyCli::DirId::Root);

    // Partial command: 'but int' -> 'buttons interactive'
    h.io.push_input("but int\n2#q\nsys reb\n");
    cli.process(1000);

    assert(h.injected_events.size() == 6);
    assert(h.injected_events[0].button == drivers::Button::Next);
    assert(h.injected_events[0].type == drivers::ButtonEventType::Press);
    assert(h.injected_events[1].button == drivers::Button::Next);
    assert(h.injected_events[1].type == drivers::ButtonEventType::Release);
    assert(h.injected_events[2].button == drivers::Button::Next);
    assert(h.injected_events[2].type == drivers::ButtonEventType::Click);
    assert(h.injected_events[3].button == drivers::Button::Select);
    assert(h.injected_events[3].type == drivers::ButtonEventType::Press);
    assert(h.injected_events[4].button == drivers::Button::Select);
    assert(h.injected_events[4].type == drivers::ButtonEventType::LongPress);
    assert(h.injected_events[5].button == drivers::Button::Select);
    assert(h.injected_events[5].type == drivers::ButtonEventType::Release);
    assert(h.io.rebooted);
}

void test_tab_autocompletion() {
    Harness h;
    auto cli = h.make_cli();

    // 1. Empty line Tab at root shows directory contents
    h.io.tx.clear();
    h.io.push_input("\t");
    cli.process(100);
    assert(h.io.tx.find("buttons") != std::string::npos);
    assert(h.io.tx.find("settings") != std::string::npos);

    // 2. Navigate to /settings/brightness and use Tab completion on command, field, and value:
    // "se\t" -> "settings ", "bri\t" -> "brightness ", "s\t" -> "set ", "mo\t" -> "mode ", "= \t" -> lists auto/manual, "a\t\n" -> "auto " and executes!
    h.config.brightness_mode = services::BrightnessMode::Manual;
    h.io.tx.clear();
    h.io.push_input("se\tbri\ts\tmo\t= \ta\t\n");
    cli.process(200);

    // Verify that 'auto' and 'manual' value suggestions were printed on '= \t'
    assert(h.io.tx.find("auto") != std::string::npos);
    assert(h.io.tx.find("manual") != std::string::npos);
    // And the completed command actually set mode to Auto!
    assert(h.config.brightness_mode == services::BrightnessMode::Auto);
}

void test_sounds_diagnostics() {
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("settings alarm", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::SettingsAlarm);
    cli.execute_line("set sound=mario", 120);
    assert(h.config.alarm_melody_index == 6);

    cli.execute_line("/system sounds", 125);
    assert(cli.current_dir() == services::TtyCli::DirId::SystemSounds);

    h.io.tx.clear();
    cli.execute_line("list", 128);
    assert(h.io.tx.find("gentle") != std::string::npos);
    assert(h.io.tx.find("urgent") != std::string::npos);
    assert(h.io.tx.find("pacman") != std::string::npos);
    assert(h.io.tx.find("tetris") != std::string::npos);
    assert(h.io.tx.find("mario") != std::string::npos);
    assert(h.io.tx.find("mortalkombat") != std::string::npos);

    cli.execute_line("play 8", 130);
    assert(h.piezo.active && h.piezo.last_freq >= 860 && h.piezo.last_freq <= 880);

    cli.execute_line("/settings alarm set volume=20", 140);
    assert(h.sound.volume_percent() == 20);
    cli.execute_line("/system sounds play 8", 150);
    h.sound.process(150 + 20'000);
    const uint8_t low_vol_duty = h.piezo.last_duty;
    cli.execute_line("/settings alarm set volume=100", 30'000);
    cli.execute_line("/system sounds play 8", 30'100);
    h.sound.process(30'100 + 20'000);
    assert(h.piezo.last_duty > low_vol_duty);

    cli.execute_line("/system sounds diag dc 150", 200);
    assert(h.piezo.active && h.piezo.last_duty == 100);

    cli.execute_line("/system sounds stop", 250);
    assert(!h.piezo.active);

    cli.execute_line("/system sounds diag tone 2400 35 100", 300);
    assert(h.piezo.active && h.piezo.last_freq == 2400 && h.piezo.last_duty == 35);

    cli.execute_line("/system sounds diag sweep 2000 2600 50 100", 400);
    h.sound.process(450);
    assert(h.piezo.active);

    cli.execute_line("/system sounds diag env duty", 500);
    assert(h.sound.envelope_mode() == services::EnvelopeMode::DutyRamp);

    cli.execute_line("/system sounds diag suite freq", 600);
    assert(h.piezo.active && h.piezo.last_freq == 1600);
}

void test_command_history() {
    Harness h;
    auto cli = h.make_cli();

    // Push 12 distinct commands through interactive input; only the latest 10 are retained.
    cli.execute_line("settings alarm", 10);
    for (int i = 1; i <= 12; ++i) {
        h.io.push_input("set volume=" + std::to_string(((i % 10) + 1) * 10) + "\n");
        cli.process(static_cast<uint64_t>(100 + i));
    }

    // Consecutive duplicate should not consume a history slot.
    h.io.push_input("set volume=30\n");
    cli.process(200);

    // Up arrow (ESC [ A) recalls the most recent command ("set volume=30").
    h.io.push_input("\x1b[A\n");
    cli.process(300);
    assert(h.config.alarm_volume_percent == 30);

    // Type a partial draft, press Up twice, then Down twice to restore draft,
    // and verify SS3/ignored CSI sequences (ESC [ 3 ~) don't corrupt the line.
    h.io.push_input("set volume=10\x1b[A\x1b[A\x1b[B\x1b[B\x1b[3~\n");
    cli.process(400);
    assert(h.config.alarm_volume_percent == 10);

    // Walk all the way back (extra Up presses clamp cleanly at oldest retained entry).
    std::string ups;
    for (int i = 0; i < 12; ++i) {
        ups += "\x1bOA";
    }
    ups += "\n";
    h.io.push_input(ups);
    cli.process(500);
    // Retained 10 entries: i=4..12 plus "set volume=10" -> oldest is i=4 -> ((4%10)+1)*10 = 50.
    assert(h.config.alarm_volume_percent == 50);
}

void test_patch_menu() {
    services::reset_all_synth_patches();
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("/system sounds patch", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::SystemSoundsPatch);

    h.io.tx.clear();
    cli.execute_line("list", 110);
    assert(h.io.tx.find("* 0: lead_square") != std::string::npos);
    assert(h.io.tx.find("drum_tom") != std::string::npos);

    cli.execute_line("select pluck", 120);
    const auto def_pluck = services::get_default_synth_patch(services::PatchId::Pluck);
    cli.execute_line("set attack=25 decay=310 sustain=15 freq-comp=off", 130);
    const auto& cur_pluck = services::get_synth_patch(services::PatchId::Pluck);
    assert(cur_pluck.env.attack_ms == 25);
    assert(cur_pluck.env.decay_ms == 310);
    assert(cur_pluck.env.sustain_pct == 15);
    assert(!cur_pluck.freq_compensate_duty);

    h.io.tx.clear();
    cli.execute_line("get", 140);
    assert(h.io.tx.find("active=pluck") != std::string::npos);
    assert(h.io.tx.find("attack=25") != std::string::npos);
    assert(h.io.tx.find("freq-comp=off") != std::string::npos);

    cli.execute_line("play", 150);
    assert(h.piezo.active);
    cli.execute_line("stop", 200);
    assert(!h.piezo.active);

    // Reset only active patch (pluck)
    cli.execute_line("reset", 210);
    assert(services::get_synth_patch(services::PatchId::Pluck).env.attack_ms == def_pluck.env.attack_ms);
    assert(services::get_synth_patch(services::PatchId::Pluck).env.decay_ms == def_pluck.env.decay_ms);
    assert(services::get_synth_patch(services::PatchId::Pluck).freq_compensate_duty == def_pluck.freq_compensate_duty);

    // Modify two patches, then reset all
    cli.execute_line("set active=lead_square attack=50 active=pad decay=420", 220);
    assert(services::get_synth_patch(services::PatchId::LeadSquare).env.attack_ms == 50);
    assert(services::get_synth_patch(services::PatchId::Pad).env.decay_ms == 420);

    cli.execute_line("reset all", 230);
    assert(services::get_synth_patch(services::PatchId::LeadSquare).env.attack_ms ==
           services::get_default_synth_patch(services::PatchId::LeadSquare).env.attack_ms);
    assert(services::get_synth_patch(services::PatchId::Pad).env.decay_ms ==
           services::get_default_synth_patch(services::PatchId::Pad).env.decay_ms);
}

void test_synth_menu() {
    services::reset_all_synth_patches();
    Harness h;
    auto cli = h.make_cli();

    cli.execute_line("/system sounds synth", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::SystemSoundsSynth);

    cli.execute_line("set patch=lead_square note-ms=100 velocity=120", 110);
    h.io.tx.clear();
    cli.execute_line("get", 120);
    assert(h.io.tx.find("patch=lead_square") != std::string::npos);
    assert(h.io.tx.find("note-ms=100") != std::string::npos);

    // Play A4 (440 Hz, 100 ms), rest 100 ms, A5 (880 Hz, 150 ms)
    uint64_t t = 1'000;
    cli.execute_line("play A4 -:100 A5:150", t);
    h.sound.process(t + 20'000ULL);  // inside first A4 note (~440 Hz with small scoop)
    assert(h.piezo.active);
    assert(h.piezo.last_freq >= 425 && h.piezo.last_freq <= 455);

    // Process through rest (20 ms release finishes, gap stays quiet)
    h.sound.process(t + 160'000ULL);
    assert(!h.piezo.active);

    // Enter second note A5 (~880 Hz)
    h.sound.process(t + 220'000ULL);
    assert(h.piezo.active);
    assert(h.piezo.last_freq >= 855 && h.piezo.last_freq <= 905);

    // Direct shorthand notes without 'play' keyword, with sharp/flat notation
    cli.execute_line("F#4 Bb4", 500'000ULL);
    h.sound.process(520'000ULL);
    assert(h.piezo.active);

    // Audition drum patch
    cli.execute_line("set patch=drum_kick", 700'000ULL);
    cli.execute_line("play C4", 710'000ULL);
    h.sound.process(712'000ULL);
    assert(h.piezo.active && h.piezo.last_freq >= 200 && h.piezo.last_freq <= 540);

    // Reject invalid note tokens cleanly
    h.io.tx.clear();
    cli.execute_line("play H5", 800'000ULL);
    assert(h.io.tx.find("Error: invalid note token") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("play -:100", 810'000ULL);
    assert(h.io.tx.find("only rests") != std::string::npos);
}

void test_midi_menu() {
    services::reset_all_synth_patches();
    Harness h;
    auto cli = h.make_cli();

    // Minimal Format 0 SMF playing A4 (note 69 = 0x45) for 480 ticks (~500 ms)
    const char* kInlineHex = "4D546864000000060000000101E04D54726B0000000D00904564836080450000FF2F00";
    cli.execute_line("/system sounds midi", 100);
    assert(cli.current_dir() == services::TtyCli::DirId::SystemSoundsMidi);

    h.io.tx.clear();
    cli.execute_line((std::string("play ") + kInlineHex).c_str(), 1'000ULL);
    assert(h.io.tx.find("Playing MIDI (35 bytes)") != std::string::npos);
    h.sound.process(20'000ULL);
    assert(h.piezo.active && h.piezo.last_freq >= 425 && h.piezo.last_freq <= 455);
    cli.execute_line("stop", 30'000ULL);
    assert(!h.piezo.active);

    // Multi-line paste mode (ending on '.')
    h.io.tx.clear();
    h.io.push_input(
        "paste\n"
        "4D 54 68 64 00 00 00 06 00 00 00 01 01 E0\n"
        "0x4D, 0x54, 0x72, 0x6B, 0x00, 0x00, 0x00, 0x0D\n"
        "00 90 45 64 83 60 80 45 00 00 FF 2F 00\n"
        ".\n");
    cli.process(100'000ULL);
    assert(h.io.tx.find("Playing MIDI (35 bytes)") != std::string::npos);
    h.sound.process(120'000ULL);
    assert(h.piezo.active);
    cli.execute_line("stop", 130'000ULL);

    // Error handling: odd nibble, bad char, bad SMF header
    h.io.tx.clear();
    cli.execute_line("play 4D546", 140'000ULL);
    assert(h.io.tx.find("odd number of hex digits") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("play 4D5Z", 150'000ULL);
    assert(h.io.tx.find("invalid hex character") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("play DE AD BE EF", 160'000ULL);
    assert(h.io.tx.find("invalid or unsupported SMF MIDI data") != std::string::npos);
}

void test_system_stats_command() {
    Harness h;
    struct StatsCtx {
        bool stats_called = false;
        bool smps_pwm = false;
    } sc;

    auto cli = services::TtyCli({
        h.io,
        h.clock,
        h.alarm,
        h.brightness,
        h.sound,
        h.night_mode,
        h.settings,
        h.config,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        "pico_clock_green",
        "0.1.0",
        nullptr,
        [](void* ud, cli::RuntimeStats& out) -> bool {
            auto* ctx = static_cast<StatsCtx*>(ud);
            ctx->stats_called = true;
            out.avg_1m_millihz = 1'050;
            out.recent_1s_millihz = 1'000;
            out.window_seconds = 60;
            out.total_ticks = 420;
            out.next_sleep_us = 1'000'000;
            out.brightness = 0;
            out.scan_running = false;
            out.night_blanked = true;
            out.sound_playing = false;
            out.buttons_active = false;
            out.usb_connected = true;
            out.smps_pwm = ctx->smps_pwm;
            return true;
        },
        &sc,
        [](void* ud, bool pwm) -> bool {
            static_cast<StatsCtx*>(ud)->smps_pwm = pwm;
            return true;
        },
        &sc,
    });

    h.io.tx.clear();
    cli.execute_line("/system stats", 100);
    assert(sc.stats_called);
    assert(h.io.tx.find("loop_1m=1.05 Hz (window=60s)") != std::string::npos);
    assert(h.io.tx.find("loop_1s=1.00 Hz total_ticks=420") != std::string::npos);
    assert(h.io.tx.find("scan=off brightness=0 night_blanked=yes") != std::string::npos);
    assert(h.io.tx.find("smps=pfm next_sleep=1000000us") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("/system smps pwm", 110);
    assert(sc.smps_pwm);
    assert(h.io.tx.find("SMPS mode: pwm") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("/system smps", 120);
    assert(h.io.tx.find("smps=pwm") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("/system smps pfm", 130);
    assert(!sc.smps_pwm);
    assert(h.io.tx.find("SMPS mode: pfm") != std::string::npos);

    h.io.tx.clear();
    cli.execute_line("/system smps bogus", 140);
    assert(h.io.tx.find("Invalid SMPS mode") != std::string::npos);
}

}  // namespace

int main() {
    test_commands_and_export_import();
    test_directory_navigation_and_partial_commands();
    test_tab_autocompletion();
    test_sounds_diagnostics();
    test_command_history();
    test_patch_menu();
    test_synth_menu();
    test_midi_menu();
    test_system_stats_command();

    std::printf("All TtyCli tests passed.\n");
    return 0;
}
