#include "services/tty_cli.hpp"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "drivers/ds3231_codec.hpp"

namespace services {

namespace {

constexpr uint64_t kWatchIntervalUs = 1'000'000;

bool eq_ci(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool parse_on_off(const char* s, bool& out) {
    if (eq_ci(s, "on") || eq_ci(s, "true") || eq_ci(s, "1") || eq_ci(s, "yes")) {
        out = true;
        return true;
    }
    if (eq_ci(s, "off") || eq_ci(s, "false") || eq_ci(s, "0") || eq_ci(s, "no")) {
        out = false;
        return true;
    }
    return false;
}

bool parse_hhmm_or_hhmmss(const char* s, int& hh, int& mm, int& ss, bool& has_sec) {
    int h = 0, m = 0, sec = 0;
    if (std::sscanf(s, "%d:%d:%d", &h, &m, &sec) == 3) {
        if (h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec > 59) {
            return false;
        }
        hh = h;
        mm = m;
        ss = sec;
        has_sec = true;
        return true;
    }
    if (std::sscanf(s, "%d:%d", &h, &m) == 2) {
        if (h < 0 || h > 23 || m < 0 || m > 59) {
            return false;
        }
        hh = h;
        mm = m;
        ss = 0;
        has_sec = false;
        return true;
    }
    return false;
}

bool parse_button_id(const char* s, drivers::Button& out) {
    if (eq_ci(s, "1") || eq_ci(s, "back") || eq_ci(s, "cancel")) {
        out = drivers::Button::Back;
        return true;
    }
    if (eq_ci(s, "2") || eq_ci(s, "next")) {
        out = drivers::Button::Next;
        return true;
    }
    if (eq_ci(s, "3") || eq_ci(s, "select") || eq_ci(s, "save")) {
        out = drivers::Button::Select;
        return true;
    }
    return false;
}

bool parse_melody_id(const char* s, uint8_t& out) {
    for (uint8_t i = 0; i < SoundService::kMelodyCount; ++i) {
        if (eq_ci(s, SoundService::melody_name(i))) {
            out = i;
            return true;
        }
    }
    char* endp = nullptr;
    const long v = std::strtol(s, &endp, 10);
    if (endp != s && *endp == '\0' && v >= 1 && v <= static_cast<long>(SoundService::kMelodyCount)) {
        out = static_cast<uint8_t>(v - 1);
        return true;
    }
    return false;
}

bool parse_percent_step(const char* s, uint8_t& out) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%s", s);
    const size_t len = std::strlen(buf);
    if (len > 0 && buf[len - 1] == '%') {
        buf[len - 1] = '\0';
    }
    char* endp = nullptr;
    const long v = std::strtol(buf, &endp, 10);
    if (endp == buf || *endp != '\0' || v < 10 || v > 100 || (v % 10) != 0) {
        return false;
    }
    out = static_cast<uint8_t>(v);
    return true;
}

const char* days_mask_name(uint8_t mask) {
    if (mask == 0x7F) {
        return "all";
    }
    if (mask == 0x1F) {
        return "weekdays";
    }
    if (mask == 0x60) {
        return "weekends";
    }
    return "custom";
}

bool parse_days_mask(const char* s, uint8_t& out) {
    if (eq_ci(s, "all")) {
        out = 0x7F;
        return true;
    }
    if (eq_ci(s, "weekdays") || eq_ci(s, "m-f")) {
        out = 0x1F;
        return true;
    }
    if (eq_ci(s, "weekends") || eq_ci(s, "s-s")) {
        out = 0x60;
        return true;
    }
    return false;
}

const char* split_kv(const char* token, char* key_buf, size_t key_cap) {
    const char* eq = std::strchr(token, '=');
    if (eq == nullptr) {
        return nullptr;
    }
    const size_t klen = static_cast<size_t>(eq - token);
    if (klen == 0 || klen >= key_cap) {
        return nullptr;
    }
    std::memcpy(key_buf, token, klen);
    key_buf[klen] = '\0';
    return eq + 1;
}

}  // namespace

TtyCli::TtyCli(TtyContext ctx) : ctx_(ctx) {}

void TtyCli::print_prompt() {
    ctx_.io.write_str("[admin@GreenClock] > ");
}

void TtyCli::process(uint64_t now_us) {
    if (mode_ == CliMode::Watch && (now_us - last_watch_us_) >= kWatchIntervalUs) {
        last_watch_us_ = now_us;
        print_watch_line();
    }

    int ch = ctx_.io.read_char();
    while (ch >= 0) {
        switch (mode_) {
            case CliMode::Command:
            case CliMode::Import:
                handle_command_char(ch, now_us);
                break;
            case CliMode::InteractiveButtons:
                handle_interactive_char(ch, now_us);
                break;
            case CliMode::Watch:
                handle_watch_char(ch);
                break;
        }
        ch = ctx_.io.read_char();
    }
}

void TtyCli::handle_command_char(int ch, uint64_t now_us) {
    if (ch == '\r' || ch == '\n') {
        ctx_.io.write_str("\r\n");
        line_buf_[line_len_] = '\0';
        if (mode_ == CliMode::Import) {
            handle_import_line(line_buf_, now_us);
        } else {
            if (line_len_ > 0) {
                execute_line(line_buf_, now_us, true);
            }
            if (mode_ == CliMode::Command) {
                print_prompt();
            }
        }
        line_len_ = 0;
        return;
    }

    if (ch == 0x08 || ch == 0x7F) {
        if (line_len_ > 0) {
            --line_len_;
            ctx_.io.write_str("\b \b");
        }
        return;
    }

    if (ch == 0x03) {  // Ctrl+C
        ctx_.io.write_str("^C\r\n");
        line_len_ = 0;
        if (mode_ == CliMode::Import) {
            mode_ = CliMode::Command;
        }
        print_prompt();
        return;
    }

    if (ch >= 0x20 && ch < 0x7F && line_len_ + 1 < sizeof(line_buf_)) {
        line_buf_[line_len_++] = static_cast<char>(ch);
        char echo[2] = {static_cast<char>(ch), '\0'};
        ctx_.io.write_str(echo);
    }
}

void TtyCli::handle_interactive_char(int ch, uint64_t now_us) {
    if (ch == 'q' || ch == 'Q' || ch == 0x03) {
        mode_ = CliMode::Command;
        ctx_.io.write_str("\r\nExited interactive button mode.\r\n");
        print_prompt();
        return;
    }
    switch (ch) {
        case '1':
            inject_button_sequence(drivers::Button::Back, false, now_us);
            break;
        case '2':
            inject_button_sequence(drivers::Button::Next, false, now_us);
            break;
        case '3':
            inject_button_sequence(drivers::Button::Select, false, now_us);
            break;
        case '!':
            inject_button_sequence(drivers::Button::Back, true, now_us);
            break;
        case '@':
            inject_button_sequence(drivers::Button::Next, true, now_us);
            break;
        case '#':
            inject_button_sequence(drivers::Button::Select, true, now_us);
            break;
        default:
            break;
    }
}

void TtyCli::handle_watch_char(int ch) {
    if (ch == 'q' || ch == 'Q' || ch == 0x03) {
        mode_ = CliMode::Command;
        ctx_.io.write_str("Exited watch mode.\r\n");
        print_prompt();
    }
}

void TtyCli::handle_import_line(const char* line, uint64_t now_us) {
    if (line[0] == '\0' || std::strcmp(line, ".") == 0) {
        mode_ = CliMode::Command;
        ctx_.config_service.save_if_changed(ctx_.config);
        ctx_.io.write_str("Import complete.\r\n");
        print_prompt();
        return;
    }
    execute_line(line, now_us, false);
}

void TtyCli::execute_line(const char* line, uint64_t now_us, bool persist) {
    if (line == nullptr) {
        return;
    }

    char copy[160]{};
    std::snprintf(copy, sizeof(copy), "%s", line);

    // Tokenize in-place
    const char* argv[16]{};
    int argc = 0;
    char* p = copy;
    while (*p != '\0' && argc < 16) {
        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p == '\0' || *p == '#') {
            break;
        }
        argv[argc++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            ++p;
        }
        if (*p != '\0') {
            *p++ = '\0';
        }
    }

    if (argc == 0) {
        return;
    }

    const char* root = argv[0];
    if (root[0] == '/') {
        ++root;
    }
    if (root[0] == '\0') {
        return;
    }

    if (eq_ci(root, "help") || eq_ci(root, "?")) {
        ctx_.io.write_str(
            "Commands:\r\n"
            "  buttons <press|longpress|interactive>\r\n"
            "  clock <get|set>\r\n"
            "  alarm <get|set|trigger>\r\n"
            "  date <get|set>\r\n"
            "  temperature <get|set>\r\n"
            "  watch\r\n"
            "  settings <brightness|button-sounds|sounds|nightmode|export|import>\r\n"
            "  system <reboot|version|about>\r\n");
        return;
    }

    if (eq_ci(root, "buttons")) {
        cmd_buttons(argc - 1, argv + 1, now_us);
    } else if (eq_ci(root, "clock")) {
        cmd_clock(argc - 1, argv + 1);
    } else if (eq_ci(root, "alarm")) {
        cmd_alarm(argc - 1, argv + 1, now_us, persist);
    } else if (eq_ci(root, "date")) {
        cmd_date(argc - 1, argv + 1);
    } else if (eq_ci(root, "temperature") || eq_ci(root, "temp")) {
        cmd_temperature(argc - 1, argv + 1, persist);
    } else if (eq_ci(root, "watch")) {
        mode_ = CliMode::Watch;
        last_watch_us_ = now_us;
        ctx_.io.write_str("Watch mode active (press 'q' to exit):\r\n");
        print_watch_line();
    } else if (eq_ci(root, "settings")) {
        cmd_settings(argc - 1, argv + 1, now_us, persist);
    } else if (eq_ci(root, "system")) {
        cmd_system(argc - 1, argv + 1);
    } else {
        write_fmt("Unknown command '%s'. Type 'help'.\r\n", root);
    }
}

void TtyCli::cmd_buttons(int argc, const char* const* argv, uint64_t now_us) {
    if (argc == 0 || eq_ci(argv[0], "?") || eq_ci(argv[0], "help")) {
        ctx_.io.write_str("Usage: buttons <press <1..3> | longpress <1..3> | interactive>\r\n");
        return;
    }
    if (eq_ci(argv[0], "interactive")) {
        mode_ = CliMode::InteractiveButtons;
        ctx_.io.write_str("Interactive mode: 1/2/3=Click (Back/Next/Select), !/@/#=LongPress, q=Exit\r\n");
        return;
    }
    if (argc < 2) {
        ctx_.io.write_str("Missing button number (1=Back, 2=Next, 3=Select)\r\n");
        return;
    }
    drivers::Button btn{};
    if (!parse_button_id(argv[1], btn)) {
        write_fmt("Invalid button '%s'\r\n", argv[1]);
        return;
    }
    if (eq_ci(argv[0], "press")) {
        inject_button_sequence(btn, false, now_us);
    } else if (eq_ci(argv[0], "longpress")) {
        inject_button_sequence(btn, true, now_us);
    } else {
        ctx_.io.write_str("Unknown buttons subcommand\r\n");
    }
}

void TtyCli::cmd_clock(int argc, const char* const* argv) {
    if (argc == 0 || eq_ci(argv[0], "get")) {
        drivers::DateTime dt{};
        const bool valid = ctx_.clock.get_time(dt);
        if (!valid) {
            ctx_.io.write_str("time=INVALID ");
        } else {
            write_fmt("time=%02d:%02d:%02d ", dt.hour, dt.minute, dt.second);
        }
        write_fmt("format=%s hourly-bell=%s\r\n",
                  ctx_.config.time_format == TimeFormat::Hour12 ? "12" : "24",
                  ctx_.config.hourly_chime_enabled ? "on" : "off");
        return;
    }

    if (!eq_ci(argv[0], "set")) {
        ctx_.io.write_str("Usage: clock <get | set [time=HH:MM[:SS]] [format=24|12] [hourly-bell=on|off]>\r\n");
        return;
    }

    bool time_changed = false;
    drivers::DateTime dt{};
    if (!ctx_.clock.get_time(dt)) {
        dt = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }

    for (int i = 1; i < argc; ++i) {
        char key[32]{};
        const char* val = split_kv(argv[i], key, sizeof(key));
        if (val == nullptr) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            bool b = false;
            if (parse_hhmm_or_hhmmss(argv[i], h, m, s, hs)) {
                dt.hour = h;
                dt.minute = m;
                dt.second = s;
                time_changed = true;
            } else if (eq_ci(argv[i], "24") || eq_ci(argv[i], "24h")) {
                ctx_.config.time_format = TimeFormat::Hour24;
            } else if (eq_ci(argv[i], "12") || eq_ci(argv[i], "12h") || eq_ci(argv[i], "am/pm")) {
                ctx_.config.time_format = TimeFormat::Hour12;
            } else if (parse_on_off(argv[i], b)) {
                ctx_.config.hourly_chime_enabled = b;
            }
            continue;
        }
        if (eq_ci(key, "time")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid time '%s'\r\n", val);
                return;
            }
            dt.hour = h;
            dt.minute = m;
            dt.second = s;
            time_changed = true;
        } else if (eq_ci(key, "format")) {
            if (eq_ci(val, "24") || eq_ci(val, "24h")) {
                ctx_.config.time_format = TimeFormat::Hour24;
            } else if (eq_ci(val, "12") || eq_ci(val, "12h") || eq_ci(val, "am/pm")) {
                ctx_.config.time_format = TimeFormat::Hour12;
            } else {
                write_fmt("Invalid format '%s'\r\n", val);
                return;
            }
        } else if (eq_ci(key, "hourly-bell")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid hourly-bell '%s'\r\n", val);
                return;
            }
            ctx_.config.hourly_chime_enabled = b;
        }
    }

    if (time_changed) {
        ctx_.clock.set_time(dt);
    }
    apply_and_save(true);
}

void TtyCli::cmd_alarm(int argc, const char* const* argv, uint64_t now_us, bool persist) {
    if (argc == 0 || eq_ci(argv[0], "get")) {
        const Alarm& a = ctx_.config.alarm0;
        write_fmt("enabled=%s time=%02u:%02u sound=%u (%s) days=%s\r\n",
                  a.enabled ? "on" : "off",
                  a.hour,
                  a.minute,
                  static_cast<unsigned>(ctx_.config.alarm_melody_index + 1u),
                  SoundService::melody_name(ctx_.config.alarm_melody_index),
                  days_mask_name(a.weekday_mask));
        return;
    }

    if (eq_ci(argv[0], "trigger")) {
        ctx_.alarm.trigger_now(now_us);
        ctx_.io.write_str("Alarm triggered.\r\n");
        return;
    }

    if (!eq_ci(argv[0], "set")) {
        ctx_.io.write_str("Usage: alarm <get | set [time=HH:MM] [enabled=on|off] [sound=1..4] [days=all|weekdays|weekends] | trigger>\r\n");
        return;
    }

    for (int i = 1; i < argc; ++i) {
        char key[32]{};
        const char* val = split_kv(argv[i], key, sizeof(key));
        if (val == nullptr) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            bool b = false;
            uint8_t mel = 0;
            if (parse_hhmm_or_hhmmss(argv[i], h, m, s, hs)) {
                ctx_.config.alarm0.hour = static_cast<uint8_t>(h);
                ctx_.config.alarm0.minute = static_cast<uint8_t>(m);
            } else if (parse_on_off(argv[i], b)) {
                ctx_.config.alarm0.enabled = b;
            } else if (parse_melody_id(argv[i], mel)) {
                ctx_.config.alarm_melody_index = mel;
            }
            continue;
        }
        if (eq_ci(key, "time")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid time '%s'\r\n", val);
                return;
            }
            ctx_.config.alarm0.hour = static_cast<uint8_t>(h);
            ctx_.config.alarm0.minute = static_cast<uint8_t>(m);
        } else if (eq_ci(key, "enabled")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid enabled '%s'\r\n", val);
                return;
            }
            ctx_.config.alarm0.enabled = b;
        } else if (eq_ci(key, "sound")) {
            uint8_t mel = 0;
            if (!parse_melody_id(val, mel)) {
                write_fmt("Invalid sound '%s'\r\n", val);
                return;
            }
            ctx_.config.alarm_melody_index = mel;
        } else if (eq_ci(key, "days")) {
            uint8_t mask = 0;
            if (!parse_days_mask(val, mask)) {
                write_fmt("Invalid days '%s'\r\n", val);
                return;
            }
            ctx_.config.alarm0.weekday_mask = mask;
        }
    }

    apply_and_save(persist);
}

void TtyCli::cmd_date(int argc, const char* const* argv) {
    if (argc == 0 || eq_ci(argv[0], "get")) {
        drivers::DateTime dt{};
        if (!ctx_.clock.get_time(dt)) {
            ctx_.io.write_str("date=INVALID\r\n");
            return;
        }
        write_fmt("date=%04d-%02d-%02d weekday=%d\r\n", dt.year, dt.month, dt.day, dt.weekday);
        return;
    }

    if (!eq_ci(argv[0], "set") || argc < 2) {
        ctx_.io.write_str("Usage: date <get | set YYYY-MM-DD>\r\n");
        return;
    }

    const char* date_str = argv[1];
    char key[16]{};
    if (const char* v = split_kv(argv[1], key, sizeof(key))) {
        date_str = v;
    }

    int y = 0, m = 0, d = 0;
    if (std::sscanf(date_str, "%d-%d-%d", &y, &m, &d) != 3) {
        write_fmt("Invalid date '%s'\r\n", date_str);
        return;
    }

    drivers::DateTime dt{};
    if (!ctx_.clock.get_time(dt)) {
        dt = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }
    dt.year = y;
    dt.month = m;
    dt.day = d;
    dt.weekday = drivers::compute_weekday(y, m, d);
    if (!drivers::is_valid_datetime(dt)) {
        write_fmt("Invalid calendar date '%s'\r\n", date_str);
        return;
    }
    ctx_.clock.set_time(dt);
    notify_ui();
}

void TtyCli::cmd_temperature(int argc, const char* const* argv, bool persist) {
    if (argc == 0 || eq_ci(argv[0], "get")) {
        float temp_c = 0.0f;
        const bool ok = ctx_.clock.get_temperature_c(temp_c);
        const bool is_f = (ctx_.config.temp_unit == TempUnit::Fahrenheit);
        if (!ok) {
            write_fmt("temperature=INVALID unit=%s\r\n", is_f ? "F" : "C");
            return;
        }
        const float val = is_f ? (temp_c * 9.0f / 5.0f + 32.0f) : temp_c;
        write_fmt("temperature=%.2f unit=%s\r\n", static_cast<double>(val), is_f ? "F" : "C");
        return;
    }

    if (!eq_ci(argv[0], "set") || argc < 2) {
        ctx_.io.write_str("Usage: temperature <get | set <C|F>>\r\n");
        return;
    }

    const char* unit_str = argv[1];
    char key[16]{};
    if (const char* v = split_kv(argv[1], key, sizeof(key))) {
        unit_str = v;
    }
    if (eq_ci(unit_str, "C") || eq_ci(unit_str, "celsius")) {
        ctx_.config.temp_unit = TempUnit::Celsius;
    } else if (eq_ci(unit_str, "F") || eq_ci(unit_str, "fahrenheit")) {
        ctx_.config.temp_unit = TempUnit::Fahrenheit;
    } else {
        write_fmt("Invalid unit '%s'\r\n", unit_str);
        return;
    }
    apply_and_save(persist);
}

void TtyCli::cmd_settings(int argc, const char* const* argv, uint64_t now_us, bool persist) {
    if (argc == 0 || eq_ci(argv[0], "?") || eq_ci(argv[0], "help")) {
        ctx_.io.write_str(
            "Settings:\r\n"
            "  brightness [get | set <auto|10..100>]\r\n"
            "  button-sounds [get | set <on|off>]\r\n"
            "  sounds <volume|list|play>\r\n"
            "  nightmode <get|set|switch>\r\n"
            "  export | import\r\n");
        return;
    }

    if (eq_ci(argv[0], "brightness")) {
        if (argc == 1 || eq_ci(argv[1], "get")) {
            if (ctx_.config.brightness_mode == BrightnessMode::Auto) {
                write_fmt("mode=auto level=%u\r\n", ctx_.brightness.current_level());
            } else {
                write_fmt("mode=manual percent=%u%%\r\n", ctx_.config.brightness_percent);
            }
            return;
        }
        const char* val = eq_ci(argv[1], "set") ? (argc >= 3 ? argv[2] : nullptr) : argv[1];
        if (val == nullptr) {
            ctx_.io.write_str("Usage: settings brightness set <auto|10..100>\r\n");
            return;
        }
        if (eq_ci(val, "auto")) {
            ctx_.config.brightness_mode = BrightnessMode::Auto;
        } else {
            uint8_t pct = 50;
            if (!parse_percent_step(val, pct)) {
                write_fmt("Invalid brightness '%s' (use auto or 10..100 step 10)\r\n", val);
                return;
            }
            ctx_.config.brightness_mode = BrightnessMode::Manual;
            ctx_.config.brightness_percent = pct;
        }
        apply_and_save(persist);
        return;
    }

    if (eq_ci(argv[0], "button-sounds")) {
        if (argc == 1 || eq_ci(argv[1], "get")) {
            write_fmt("button-sounds=%s\r\n", ctx_.config.button_sound_enabled ? "on" : "off");
            return;
        }
        const char* val = eq_ci(argv[1], "set") ? (argc >= 3 ? argv[2] : nullptr) : argv[1];
        bool b = false;
        if (val == nullptr || !parse_on_off(val, b)) {
            ctx_.io.write_str("Usage: settings button-sounds set <on|off>\r\n");
            return;
        }
        ctx_.config.button_sound_enabled = b;
        apply_and_save(persist);
        return;
    }

    if (eq_ci(argv[0], "sounds")) {
        cmd_settings_sounds(argc - 1, argv + 1, now_us, persist);
    } else if (eq_ci(argv[0], "nightmode")) {
        cmd_settings_nightmode(argc - 1, argv + 1, persist);
    } else if (eq_ci(argv[0], "export")) {
        cmd_export();
    } else if (eq_ci(argv[0], "import")) {
        mode_ = CliMode::Import;
        ctx_.io.write_str("Paste configuration commands (empty line or '.' to finish):\r\n");
    } else {
        write_fmt("Unknown settings command '%s'\r\n", argv[0]);
    }
}

void TtyCli::cmd_settings_sounds(int argc, const char* const* argv, uint64_t now_us, bool persist) {
    if (argc == 0 || eq_ci(argv[0], "list")) {
        for (uint8_t i = 0; i < SoundService::kMelodyCount; ++i) {
            write_fmt("  %u: %s\r\n", static_cast<unsigned>(i + 1u), SoundService::melody_name(i));
        }
        return;
    }
    if (eq_ci(argv[0], "play")) {
        if (argc < 2) {
            ctx_.io.write_str("Usage: settings sounds play <1..4|name>\r\n");
            return;
        }
        uint8_t mel = 0;
        if (!parse_melody_id(argv[1], mel)) {
            write_fmt("Invalid sound '%s'\r\n", argv[1]);
            return;
        }
        ctx_.sound.play_melody_preview(mel, now_us);
        write_fmt("Playing %u: %s\r\n", static_cast<unsigned>(mel + 1u), SoundService::melody_name(mel));
        return;
    }
    if (eq_ci(argv[0], "volume")) {
        if (argc == 1 || eq_ci(argv[1], "get")) {
            write_fmt("volume=%u%%\r\n", ctx_.config.alarm_volume_percent);
            return;
        }
        const char* val = eq_ci(argv[1], "set") ? (argc >= 3 ? argv[2] : nullptr) : argv[1];
        uint8_t pct = 80;
        if (val == nullptr || !parse_percent_step(val, pct)) {
            ctx_.io.write_str("Usage: settings sounds volume set <10..100>\r\n");
            return;
        }
        ctx_.config.alarm_volume_percent = pct;
        apply_and_save(persist);
        return;
    }
    ctx_.io.write_str("Usage: settings sounds <list | play <1..4> | volume [get|set <10..100>]>\r\n");
}

void TtyCli::cmd_settings_nightmode(int argc, const char* const* argv, bool persist) {
    if (argc == 0 || eq_ci(argv[0], "get")) {
        const char* ov = "auto";
        if (ctx_.night_mode.override_mode() == NightOverride::ForceOn) {
            ov = "on";
        } else if (ctx_.night_mode.override_mode() == NightOverride::ForceOff) {
            ov = "off";
        }
        write_fmt("enabled=%s start=%02u:%02u end=%02u:%02u override=%s active=%s\r\n",
                  ctx_.config.night_mode.enabled ? "on" : "off",
                  ctx_.config.night_mode.start_hour,
                  ctx_.config.night_mode.start_minute,
                  ctx_.config.night_mode.end_hour,
                  ctx_.config.night_mode.end_minute,
                  ov,
                  ctx_.night_mode.is_active() ? "yes" : "no");
        return;
    }

    if (eq_ci(argv[0], "switch")) {
        if (argc < 2) {
            ctx_.io.write_str("Usage: settings nightmode switch <on|off|auto>\r\n");
            return;
        }
        if (eq_ci(argv[1], "on")) {
            ctx_.night_mode.set_override(NightOverride::ForceOn);
        } else if (eq_ci(argv[1], "off")) {
            ctx_.night_mode.set_override(NightOverride::ForceOff);
        } else if (eq_ci(argv[1], "auto")) {
            ctx_.night_mode.set_override(NightOverride::Auto);
        } else {
            write_fmt("Invalid switch mode '%s'\r\n", argv[1]);
        }
        notify_ui();
        return;
    }

    if (!eq_ci(argv[0], "set")) {
        ctx_.io.write_str("Usage: settings nightmode <get | set [enabled=on|off] [start=HH:MM] [end=HH:MM] | switch <on|off|auto>>\r\n");
        return;
    }

    for (int i = 1; i < argc; ++i) {
        char key[32]{};
        const char* val = split_kv(argv[i], key, sizeof(key));
        if (val == nullptr) {
            continue;
        }
        if (eq_ci(key, "enabled")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                return;
            }
            ctx_.config.night_mode.enabled = b;
        } else if (eq_ci(key, "start")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                return;
            }
            ctx_.config.night_mode.start_hour = static_cast<uint8_t>(h);
            ctx_.config.night_mode.start_minute = static_cast<uint8_t>(m);
        } else if (eq_ci(key, "end")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                return;
            }
            ctx_.config.night_mode.end_hour = static_cast<uint8_t>(h);
            ctx_.config.night_mode.end_minute = static_cast<uint8_t>(m);
        }
    }

    apply_and_save(persist);
}

void TtyCli::cmd_system(int argc, const char* const* argv) {
    if (argc == 0 || eq_ci(argv[0], "about")) {
        ctx_.io.write_str("Waveshare Pico-Clock-Green Firmware (RP2040, C++17 cooperative runtime)\r\n");
        return;
    }
    if (eq_ci(argv[0], "version")) {
        write_fmt("%s v%s (%s %s)\r\n", ctx_.firmware_name, ctx_.firmware_version, __DATE__, __TIME__);
        return;
    }
    if (eq_ci(argv[0], "reboot")) {
        ctx_.io.write_str("Rebooting...\r\n");
        ctx_.io.reboot();
        return;
    }
    ctx_.io.write_str("Usage: system <reboot|version|about>\r\n");
}

void TtyCli::cmd_export() {
    ctx_.io.write_str("# GreenClock configuration export (v2)\r\n");
    write_fmt("/clock set format=%s hourly-bell=%s\r\n",
              ctx_.config.time_format == TimeFormat::Hour12 ? "12" : "24",
              ctx_.config.hourly_chime_enabled ? "on" : "off");
    write_fmt("/alarm set enabled=%s time=%02u:%02u sound=%u days=%s\r\n",
              ctx_.config.alarm0.enabled ? "on" : "off",
              ctx_.config.alarm0.hour,
              ctx_.config.alarm0.minute,
              static_cast<unsigned>(ctx_.config.alarm_melody_index + 1u),
              days_mask_name(ctx_.config.alarm0.weekday_mask));
    write_fmt("/temperature set %s\r\n",
              ctx_.config.temp_unit == TempUnit::Fahrenheit ? "F" : "C");
    if (ctx_.config.brightness_mode == BrightnessMode::Auto) {
        ctx_.io.write_str("/settings brightness set auto\r\n");
    } else {
        write_fmt("/settings brightness set %u\r\n", ctx_.config.brightness_percent);
    }
    write_fmt("/settings button-sounds set %s\r\n",
              ctx_.config.button_sound_enabled ? "on" : "off");
    write_fmt("/settings sounds volume set %u\r\n", ctx_.config.alarm_volume_percent);
    write_fmt("/settings nightmode set enabled=%s start=%02u:%02u end=%02u:%02u\r\n",
              ctx_.config.night_mode.enabled ? "on" : "off",
              ctx_.config.night_mode.start_hour,
              ctx_.config.night_mode.start_minute,
              ctx_.config.night_mode.end_hour,
              ctx_.config.night_mode.end_minute);
}

void TtyCli::print_watch_line() {
    drivers::DateTime dt{};
    const bool valid = ctx_.clock.get_time(dt);
    float temp_c = 0.0f;
    const bool temp_ok = ctx_.clock.get_temperature_c(temp_c);
    const bool is_f = (ctx_.config.temp_unit == TempUnit::Fahrenheit);
    const float temp_disp = is_f ? (temp_c * 9.0f / 5.0f + 32.0f) : temp_c;

    write_fmt("%04d-%02d-%02d %02d:%02d:%02d | Temp: ",
              valid ? dt.year : 0, valid ? dt.month : 0, valid ? dt.day : 0,
              valid ? dt.hour : 0, valid ? dt.minute : 0, valid ? dt.second : 0);
    if (temp_ok) {
        write_fmt("%.2f %s", static_cast<double>(temp_disp), is_f ? "F" : "C");
    } else {
        ctx_.io.write_str("ERR");
    }
    write_fmt(" | Bright: %u (%s) | Night: %s | Alarm: %s (%02u:%02u)\r\n",
              ctx_.brightness.current_level(),
              ctx_.config.brightness_mode == BrightnessMode::Auto ? "Auto" : "Manual",
              ctx_.night_mode.is_active() ? "ON" : "OFF",
              ctx_.config.alarm0.enabled ? "ON" : "OFF",
              ctx_.config.alarm0.hour,
              ctx_.config.alarm0.minute);
}

void TtyCli::inject_button_sequence(drivers::Button btn, bool long_press, uint64_t now_us) {
    if (ctx_.inject_button == nullptr) {
        return;
    }
    ctx_.inject_button(ctx_.inject_user_data, {btn, drivers::ButtonEventType::Press, now_us});
    ctx_.inject_button(ctx_.inject_user_data,
                       {btn, long_press ? drivers::ButtonEventType::LongPress : drivers::ButtonEventType::Click, now_us});
    ctx_.inject_button(ctx_.inject_user_data, {btn, drivers::ButtonEventType::Release, now_us});
}

void TtyCli::apply_and_save(bool persist) {
    ctx_.brightness.set_mode(ctx_.config.brightness_mode);
    ctx_.brightness.set_manual_level(brightness_percent_to_level(ctx_.config.brightness_percent));
    ctx_.sound.set_volume_percent(ctx_.config.alarm_volume_percent);
    ctx_.sound.set_alarm_melody(ctx_.config.alarm_melody_index);
    ctx_.alarm.set_hourly_chime_enabled(ctx_.config.hourly_chime_enabled);
    ctx_.alarm.set_alarm(0, ctx_.config.alarm0);
    ctx_.night_mode.set_config(ctx_.config.night_mode);
    if (persist) {
        ctx_.config_service.save_if_changed(ctx_.config);
    }
    notify_ui();
}

void TtyCli::notify_ui() {
    if (ctx_.on_ui_changed != nullptr) {
        ctx_.on_ui_changed(ctx_.ui_user_data);
    }
}

void TtyCli::write_fmt(const char* fmt, ...) {
    char buf[192]{};
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    ctx_.io.write_str(buf);
}

}  // namespace services
