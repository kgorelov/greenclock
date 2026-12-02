#include "services/tty_cli.hpp"

#include <array>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "drivers/ds3231_codec.hpp"

namespace services {

namespace {

constexpr uint64_t kWatchIntervalUs = 1'000'000;

using DirId = TtyCli::DirId;

struct SubDirSpec {
    DirId parent;
    const char* name;
    DirId target;
};

struct CmdSpec {
    DirId dir;
    const char* name;
};

struct FieldSpec {
    DirId dir;
    const char* name;
    bool writable;
    const char* const* values;
    size_t value_count;
};

constexpr const char* kValuesOnOff[] = {"on", "off"};
constexpr const char* kValuesFormat[] = {"24", "12", "am/pm"};
constexpr const char* kValuesSound[] = {
    "1", "2", "3", "4", "5", "6", "7", "8",
    "gentle", "classic", "chime", "urgent",
    "pacman", "tetris", "mario", "mortalkombat",
};
constexpr size_t kValuesSoundCount = sizeof(kValuesSound) / sizeof(kValuesSound[0]);
constexpr const char* kValuesDiagSubcmds[] = {"dc", "tone", "burst", "sweep", "env", "suite"};
constexpr const char* kValuesDiagEnv[] = {"none", "duty", "burst"};
constexpr const char* kValuesDiagSuite[] = {"freq", "duty", "burst", "move"};
constexpr const char* kValuesDays[] = {"all", "weekdays", "weekends"};
constexpr const char* kValuesTempUnit[] = {"C", "F"};
constexpr const char* kValuesBrightMode[] = {"auto", "manual"};
constexpr const char* kValuesPercent[] = {"10", "20", "30", "40", "50", "60", "70", "80", "90", "100"};
constexpr const char* kValuesOverride[] = {"auto", "on", "off"};
constexpr const char* kValuesButtons[] = {"1", "2", "3", "back", "next", "select"};

constexpr SubDirSpec kSubDirs[] = {
    {DirId::Root, "buttons", DirId::Buttons},
    {DirId::Root, "clock", DirId::Clock},
    {DirId::Root, "alarm", DirId::Alarm},
    {DirId::Root, "date", DirId::Date},
    {DirId::Root, "temperature", DirId::Temperature},
    {DirId::Root, "settings", DirId::Settings},
    {DirId::Root, "system", DirId::System},
    {DirId::Settings, "brightness", DirId::SettingsBrightness},
    {DirId::Settings, "button-sounds", DirId::SettingsButtonSounds},
    {DirId::Settings, "sounds", DirId::SettingsSounds},
    {DirId::Settings, "nightmode", DirId::SettingsNightMode},
};

constexpr CmdSpec kCommands[] = {
    {DirId::Root, "watch"},
    {DirId::Root, "help"},
    {DirId::Buttons, "press"},
    {DirId::Buttons, "longpress"},
    {DirId::Buttons, "interactive"},
    {DirId::Clock, "get"},
    {DirId::Clock, "set"},
    {DirId::Alarm, "get"},
    {DirId::Alarm, "set"},
    {DirId::Alarm, "trigger"},
    {DirId::Date, "get"},
    {DirId::Date, "set"},
    {DirId::Temperature, "get"},
    {DirId::Temperature, "set"},
    {DirId::Settings, "get"},
    {DirId::Settings, "set"},
    {DirId::Settings, "export"},
    {DirId::Settings, "import"},
    {DirId::SettingsBrightness, "get"},
    {DirId::SettingsBrightness, "set"},
    {DirId::SettingsButtonSounds, "get"},
    {DirId::SettingsButtonSounds, "set"},
    {DirId::SettingsSounds, "get"},
    {DirId::SettingsSounds, "set"},
    {DirId::SettingsSounds, "list"},
    {DirId::SettingsSounds, "play"},
    {DirId::SettingsSounds, "stop"},
    {DirId::SettingsSounds, "diag"},
    {DirId::SettingsNightMode, "get"},
    {DirId::SettingsNightMode, "set"},
    {DirId::SettingsNightMode, "switch"},
    {DirId::System, "reboot"},
    {DirId::System, "version"},
    {DirId::System, "about"},
};

constexpr FieldSpec kFields[] = {
    {DirId::Clock, "time", true, nullptr, 0},
    {DirId::Clock, "format", true, kValuesFormat, 3},
    {DirId::Clock, "hourly-bell", true, kValuesOnOff, 2},

    {DirId::Alarm, "enabled", true, kValuesOnOff, 2},
    {DirId::Alarm, "time", true, nullptr, 0},
    {DirId::Alarm, "sound", true, kValuesSound, kValuesSoundCount},
    {DirId::Alarm, "days", true, kValuesDays, 3},

    {DirId::Date, "date", true, nullptr, 0},
    {DirId::Date, "weekday", false, nullptr, 0},

    {DirId::Temperature, "temperature", false, nullptr, 0},
    {DirId::Temperature, "unit", true, kValuesTempUnit, 2},

    {DirId::SettingsBrightness, "mode", true, kValuesBrightMode, 2},
    {DirId::SettingsBrightness, "level", true, kValuesPercent, 10},

    {DirId::SettingsButtonSounds, "enabled", true, kValuesOnOff, 2},

    {DirId::SettingsSounds, "volume", true, kValuesPercent, 10},
    {DirId::SettingsSounds, "sound", true, kValuesSound, kValuesSoundCount},

    {DirId::SettingsNightMode, "enabled", true, kValuesOnOff, 2},
    {DirId::SettingsNightMode, "start", true, nullptr, 0},
    {DirId::SettingsNightMode, "end", true, nullptr, 0},
    {DirId::SettingsNightMode, "override", true, kValuesOverride, 3},
    {DirId::SettingsNightMode, "active", false, nullptr, 0},
};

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
        case DirId::SettingsSounds:
            return "/settings/sounds";
        case DirId::SettingsNightMode:
            return "/settings/nightmode";
        case DirId::System:
            return "/system";
    }
    return "";
}

DirId parent_dir(DirId dir) {
    switch (dir) {
        case DirId::SettingsBrightness:
        case DirId::SettingsButtonSounds:
        case DirId::SettingsSounds:
        case DirId::SettingsNightMode:
            return DirId::Settings;
        default:
            return DirId::Root;
    }
}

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

bool starts_with_ci(const char* str, const char* prefix) {
    if (str == nullptr || prefix == nullptr) {
        return false;
    }
    while (*prefix != '\0') {
        if (*str == '\0' ||
            std::tolower(static_cast<unsigned char>(*str)) !=
                std::tolower(static_cast<unsigned char>(*prefix))) {
            return false;
        }
        ++str;
        ++prefix;
    }
    return true;
}

bool parse_on_off(const char* s, bool& out) {
    if (starts_with_ci("on", s) || eq_ci(s, "true") || eq_ci(s, "1") || starts_with_ci("yes", s)) {
        if (eq_ci(s, "o")) {
            return false;  // Ambiguous between on and off
        }
        out = true;
        return true;
    }
    if (starts_with_ci("off", s) || eq_ci(s, "false") || eq_ci(s, "0") || starts_with_ci("no", s)) {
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
    if (eq_ci(s, "1") || starts_with_ci("back", s) || starts_with_ci("cancel", s)) {
        out = drivers::Button::Back;
        return true;
    }
    if (eq_ci(s, "2") || starts_with_ci("next", s)) {
        out = drivers::Button::Next;
        return true;
    }
    if (eq_ci(s, "3") || starts_with_ci("select", s) || starts_with_ci("save", s)) {
        out = drivers::Button::Select;
        return true;
    }
    return false;
}

bool parse_melody_id(const char* s, uint8_t& out) {
    int matches = 0;
    uint8_t matched_idx = 0;
    for (uint8_t i = 0; i < SoundService::kMelodyCount; ++i) {
        if (eq_ci(s, SoundService::melody_name(i))) {
            out = i;
            return true;
        }
        if (starts_with_ci(SoundService::melody_name(i), s)) {
            ++matches;
            matched_idx = i;
        }
    }
    if (matches == 1) {
        out = matched_idx;
        return true;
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

bool parse_u16_range(const char* s, uint16_t min_v, uint16_t max_v, uint16_t& out) {
    char* endp = nullptr;
    const long v = std::strtol(s, &endp, 10);
    if (endp == s || *endp != '\0' || v < static_cast<long>(min_v) || v > static_cast<long>(max_v)) {
        return false;
    }
    out = static_cast<uint16_t>(v);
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
    if (starts_with_ci("all", s)) {
        out = 0x7F;
        return true;
    }
    if (starts_with_ci("weekdays", s) || eq_ci(s, "m-f")) {
        if (eq_ci(s, "w") || eq_ci(s, "we") || eq_ci(s, "wee") || eq_ci(s, "week")) {
            return false;  // Ambiguous between weekdays and weekends
        }
        out = 0x1F;
        return true;
    }
    if (starts_with_ci("weekends", s) || eq_ci(s, "s-s")) {
        out = 0x60;
        return true;
    }
    return false;
}

/**
 * Tokenizes an input string, splitting on whitespace and treating '=' as a
 * standalone token so 'mode=auto' and 'mode = auto' produce identical tokens.
 */
int tokenize_line(const char* line, char* storage, size_t storage_cap, const char** argv, int max_args) {
    int argc = 0;
    size_t out_pos = 0;
    const char* p = line;

    while (*p != '\0' && argc < max_args) {
        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p == '\0' || *p == '#') {
            break;
        }
        if (*p == '=') {
            if (out_pos + 2 >= storage_cap) {
                break;
            }
            argv[argc++] = &storage[out_pos];
            storage[out_pos++] = '=';
            storage[out_pos++] = '\0';
            ++p;
            continue;
        }

        argv[argc++] = &storage[out_pos];
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '=' && *p != '#') {
            if (out_pos + 1 < storage_cap) {
                storage[out_pos++] = *p;
            }
            ++p;
        }
        if (out_pos < storage_cap) {
            storage[out_pos++] = '\0';
        }
    }
    return argc;
}

enum class EntryKind : uint8_t {
    None = 0,
    SubDir,
    Command,
    Field,
};

struct ResolvedEntry {
    EntryKind kind = EntryKind::None;
    const char* name = nullptr;
    DirId subdir_target = DirId::Root;
    bool ambiguous = false;
};

ResolvedEntry resolve_dir_entry(DirId dir, const char* token, bool include_fields = false) {
    ResolvedEntry result{};
    int matches = 0;

    for (const auto& sd : kSubDirs) {
        if (sd.parent != dir) {
            continue;
        }
        if (eq_ci(sd.name, token)) {
            return {EntryKind::SubDir, sd.name, sd.target, false};
        }
        if (starts_with_ci(sd.name, token)) {
            result = {EntryKind::SubDir, sd.name, sd.target, false};
            ++matches;
        }
    }

    for (const auto& cmd : kCommands) {
        if (cmd.dir != dir) {
            continue;
        }
        if (eq_ci(cmd.name, token)) {
            return {EntryKind::Command, cmd.name, dir, false};
        }
        if (starts_with_ci(cmd.name, token)) {
            result = {EntryKind::Command, cmd.name, dir, false};
            ++matches;
        }
    }

    if (include_fields) {
        for (const auto& f : kFields) {
            if (f.dir != dir) {
                continue;
            }
            if (eq_ci(f.name, token)) {
                return {EntryKind::Field, f.name, dir, false};
            }
            if (starts_with_ci(f.name, token)) {
                result = {EntryKind::Field, f.name, dir, false};
                ++matches;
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

const FieldSpec* resolve_field(DirId dir, const char* token, bool writable_only, bool& ambiguous) {
    ambiguous = false;
    const FieldSpec* matched = nullptr;
    int matches = 0;
    for (const auto& f : kFields) {
        if (f.dir != dir || (writable_only && !f.writable)) {
            continue;
        }
        if (eq_ci(f.name, token)) {
            return &f;
        }
        if (starts_with_ci(f.name, token)) {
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

}  // namespace

TtyCli::TtyCli(TtyContext ctx) : ctx_(ctx) {}

void TtyCli::print_prompt() {
    write_fmt("[admin@GreenClock] %s> ", dir_path(cwd_));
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
    if (mode_ == CliMode::Command) {
        if (esc_state_ == EscState::Esc) {
            if (ch == '[' || ch == 'O') {
                esc_state_ = EscState::Csi;
                return;
            }
            esc_state_ = EscState::None;
            if (ch == 0x1B) {
                esc_state_ = EscState::Esc;
            }
            return;
        }
        if (esc_state_ == EscState::Csi) {
            // Eat parameter/intermediate bytes (e.g. '3' in ESC [ 3 ~) until final byte [0x40..0x7E].
            if (ch >= 0x20 && ch < 0x40) {
                return;
            }
            esc_state_ = EscState::None;
            if (ch == 'A') {
                recall_history(+1);
            } else if (ch == 'B') {
                recall_history(-1);
            }
            return;
        }
        if (ch == 0x1B) {
            esc_state_ = EscState::Esc;
            return;
        }
    }

    if (ch == '\t' && mode_ == CliMode::Command) {
        history_pos_ = -1;
        handle_tab_completion();
        return;
    }

    if (ch == '\r' || ch == '\n') {
        ctx_.io.write_str("\r\n");
        line_buf_[line_len_] = '\0';
        history_pos_ = -1;
        saved_draft_len_ = 0;
        esc_state_ = EscState::None;
        if (mode_ == CliMode::Import) {
            handle_import_line(line_buf_, now_us);
        } else {
            if (line_len_ > 0) {
                push_history(line_buf_);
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
            history_pos_ = -1;
            ctx_.io.write_str("\b \b");
        }
        return;
    }

    if (ch == 0x03) {  // Ctrl+C
        ctx_.io.write_str("^C\r\n");
        line_len_ = 0;
        history_pos_ = -1;
        saved_draft_len_ = 0;
        esc_state_ = EscState::None;
        if (mode_ == CliMode::Import) {
            mode_ = CliMode::Command;
        }
        print_prompt();
        return;
    }

    if (ch >= 0x20 && ch < 0x7F && line_len_ + 1 < sizeof(line_buf_)) {
        history_pos_ = -1;
        line_buf_[line_len_++] = static_cast<char>(ch);
        char echo[2] = {static_cast<char>(ch), '\0'};
        ctx_.io.write_str(echo);
    }
}

void TtyCli::push_history(const char* line) {
    if (line == nullptr) {
        return;
    }
    bool has_non_ws = false;
    for (const char* p = line; *p != '\0'; ++p) {
        if (!std::isspace(static_cast<unsigned char>(*p))) {
            has_non_ws = true;
            break;
        }
    }
    if (!has_non_ws) {
        return;
    }
    if (history_count_ > 0 && std::strcmp(history_[0].data(), line) == 0) {
        return;
    }

    const size_t shift_count = (history_count_ < kHistoryCapacity) ? history_count_ : (kHistoryCapacity - 1);
    for (size_t i = shift_count; i > 0; --i) {
        history_[i] = history_[i - 1];
    }
    std::snprintf(history_[0].data(), kLineCapacity, "%s", line);
    if (history_count_ < kHistoryCapacity) {
        ++history_count_;
    }
}

void TtyCli::recall_history(int delta) {
    if (history_count_ == 0) {
        return;
    }

    if (delta > 0) {
        if (history_pos_ + 1 >= static_cast<int>(history_count_)) {
            return;
        }
        if (history_pos_ == -1) {
            line_buf_[line_len_] = '\0';
            std::memcpy(saved_draft_, line_buf_, line_len_ + 1);
            saved_draft_len_ = line_len_;
        }
        ++history_pos_;
        const char* entry = history_[static_cast<size_t>(history_pos_)].data();
        replace_line(entry, std::strlen(entry));
    } else if (delta < 0) {
        if (history_pos_ < 0) {
            return;
        }
        --history_pos_;
        if (history_pos_ < 0) {
            replace_line(saved_draft_, saved_draft_len_);
        } else {
            const char* entry = history_[static_cast<size_t>(history_pos_)].data();
            replace_line(entry, std::strlen(entry));
        }
    }
}

void TtyCli::replace_line(const char* text, size_t len) {
    for (size_t i = 0; i < line_len_; ++i) {
        ctx_.io.write_str("\b \b");
    }
    const size_t copy_len = (len < kLineCapacity) ? len : (kLineCapacity - 1);
    if (copy_len > 0) {
        std::memcpy(line_buf_, text, copy_len);
    }
    line_buf_[copy_len] = '\0';
    line_len_ = copy_len;
    if (copy_len > 0) {
        ctx_.io.write_str(line_buf_);
    }
}

void TtyCli::handle_tab_completion() {
    line_buf_[line_len_] = '\0';

    // Split line into completed prefix text and the trailing partial token being completed.
    size_t tok_start = line_len_;
    while (tok_start > 0) {
        const char c = line_buf_[tok_start - 1];
        if (c == ' ' || c == '\t' || c == '=' || c == '/') {
            break;
        }
        --tok_start;
    }

    char partial[64]{};
    const size_t partial_len = line_len_ - tok_start;
    if (partial_len < sizeof(partial)) {
        std::memcpy(partial, &line_buf_[tok_start], partial_len);
        partial[partial_len] = '\0';
    }

    // Tokenize everything before tok_start to determine current completion context.
    char head_line[160]{};
    std::memcpy(head_line, line_buf_, tok_start);
    head_line[tok_start] = '\0';

    DirId ctx_dir = cwd_;
    const char* p_head = head_line;
    while (*p_head == ' ' || *p_head == '\t') {
        ++p_head;
    }
    if (*p_head == '/') {
        ctx_dir = DirId::Root;
        ++p_head;
    }

    char storage[160]{};
    const char* argv[16]{};
    const int argc = tokenize_line(p_head, storage, sizeof(storage), argv, 16);

    int idx = 0;
    while (idx < argc) {
        if (std::strcmp(argv[idx], "..") == 0) {
            ctx_dir = parent_dir(ctx_dir);
            ++idx;
            continue;
        }
        const ResolvedEntry e = resolve_dir_entry(ctx_dir, argv[idx], false);
        if (!e.ambiguous && e.kind == EntryKind::SubDir) {
            ctx_dir = e.subdir_target;
            ++idx;
        } else {
            break;
        }
    }

    const char* candidates[32]{};
    const char* candidate_kinds[32]{};
    size_t cand_count = 0;
    bool append_space = true;

    auto add_candidate = [&](const char* name, const char* kind) {
        if (cand_count < 32 && starts_with_ci(name, partial)) {
            candidates[cand_count] = name;
            candidate_kinds[cand_count] = kind;
            ++cand_count;
        }
    };

    if (idx == argc) {
        // Completing at directory level: offer subdirectories, commands, and (when empty) fields.
        for (const auto& sd : kSubDirs) {
            if (sd.parent == ctx_dir) {
                add_candidate(sd.name, "dir");
            }
        }
        for (const auto& cmd : kCommands) {
            if (cmd.dir == ctx_dir) {
                add_candidate(cmd.name, "cmd");
            }
        }
        if (partial_len == 0) {
            for (const auto& f : kFields) {
                if (f.dir == ctx_dir) {
                    add_candidate(f.name, f.writable ? "field (rw)" : "field (ro)");
                }
            }
        }
    } else {
        // Inside a command in ctx_dir
        const ResolvedEntry cmd_entry = resolve_dir_entry(ctx_dir, argv[idx], true);
        if (!cmd_entry.ambiguous && cmd_entry.kind == EntryKind::Command) {
            if (eq_ci(cmd_entry.name, "get")) {
                for (const auto& f : kFields) {
                    if (f.dir == ctx_dir) {
                        add_candidate(f.name, "field");
                    }
                }
            } else if (eq_ci(cmd_entry.name, "set")) {
                // Determine if we are completing a field name or a field's value
                const char* last_tok = (argc > idx + 1) ? argv[argc - 1] : nullptr;
                const char* prev_tok = (argc > idx + 2) ? argv[argc - 2] : nullptr;
                const FieldSpec* value_field = nullptr;
                bool amb = false;

                if (last_tok != nullptr && std::strcmp(last_tok, "=") == 0 && prev_tok != nullptr) {
                    value_field = resolve_field(ctx_dir, prev_tok, true, amb);
                } else if (last_tok != nullptr) {
                    const FieldSpec* f = resolve_field(ctx_dir, last_tok, true, amb);
                    if (f != nullptr && (prev_tok == nullptr || std::strcmp(prev_tok, "=") != 0)) {
                        value_field = f;
                    }
                }

                if (value_field != nullptr) {
                    for (size_t i = 0; i < value_field->value_count; ++i) {
                        add_candidate(value_field->values[i], "value");
                    }
                } else {
                    for (const auto& f : kFields) {
                        if (f.dir == ctx_dir && f.writable) {
                            add_candidate(f.name, "field");
                        }
                    }
                }
            } else if (eq_ci(cmd_entry.name, "press") || eq_ci(cmd_entry.name, "longpress")) {
                for (const char* v : kValuesButtons) {
                    add_candidate(v, "button");
                }
            } else if (eq_ci(cmd_entry.name, "play")) {
                for (const char* v : kValuesSound) {
                    add_candidate(v, "sound");
                }
            } else if (eq_ci(cmd_entry.name, "diag")) {
                if (argc == idx + 1) {
                    for (const char* v : kValuesDiagSubcmds) {
                        add_candidate(v, "diag");
                    }
                } else if (argc == idx + 2) {
                    if (eq_ci(argv[idx + 1], "env")) {
                        for (const char* v : kValuesDiagEnv) {
                            add_candidate(v, "env");
                        }
                    } else if (eq_ci(argv[idx + 1], "suite")) {
                        for (const char* v : kValuesDiagSuite) {
                            add_candidate(v, "suite");
                        }
                    }
                }
            } else if (eq_ci(cmd_entry.name, "switch")) {
                for (const char* v : kValuesOverride) {
                    add_candidate(v, "mode");
                }
            }
        }
    }

    if (cand_count == 0) {
        return;
    }

    if (partial_len > 0 && cand_count == 1) {
        const char* full = candidates[0];
        const size_t full_len = std::strlen(full);
        if (tok_start + full_len + 2 < sizeof(line_buf_)) {
            for (size_t i = partial_len; i < full_len; ++i) {
                line_buf_[line_len_++] = full[i];
                char echo[2] = {full[i], '\0'};
                ctx_.io.write_str(echo);
            }
            if (append_space) {
                line_buf_[line_len_++] = ' ';
                ctx_.io.write_str(" ");
            }
            line_buf_[line_len_] = '\0';
        }
        return;
    }

    // Compute longest common prefix when partial_len > 0 and cand_count > 1
    if (partial_len > 0 && cand_count > 1) {
        size_t lcp = std::strlen(candidates[0]);
        for (size_t i = 1; i < cand_count; ++i) {
            size_t j = 0;
            while (j < lcp && candidates[i][j] != '\0' &&
                   std::tolower(static_cast<unsigned char>(candidates[0][j])) ==
                       std::tolower(static_cast<unsigned char>(candidates[i][j]))) {
                ++j;
            }
            lcp = j;
        }
        while (line_len_ - tok_start < lcp && line_len_ + 1 < sizeof(line_buf_)) {
            const char c = candidates[0][line_len_ - tok_start];
            line_buf_[line_len_++] = c;
            char echo[2] = {c, '\0'};
            ctx_.io.write_str(echo);
        }
        line_buf_[line_len_] = '\0';
    }

    ctx_.io.write_str("\r\n");
    for (size_t i = 0; i < cand_count; ++i) {
        write_fmt("  %-16s (%s)\r\n", candidates[i], candidate_kinds[i]);
    }
    print_prompt();
    ctx_.io.write_str(line_buf_);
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

    const char* p = line;
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (*p == '\0' || *p == '#') {
        return;
    }

    DirId cur_dir = cwd_;
    if (*p == '/') {
        cur_dir = DirId::Root;
        ++p;
        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p == '\0') {
            cwd_ = DirId::Root;
            return;
        }
    }

    char storage[160]{};
    const char* argv[20]{};
    const int argc = tokenize_line(p, storage, sizeof(storage), argv, 20);
    if (argc == 0) {
        return;
    }

    int idx = 0;
    while (idx < argc) {
        if (std::strcmp(argv[idx], "..") == 0) {
            cur_dir = parent_dir(cur_dir);
            ++idx;
            if (idx == argc) {
                cwd_ = cur_dir;
                return;
            }
            continue;
        }
        if (std::strcmp(argv[idx], "/") == 0) {
            cur_dir = DirId::Root;
            ++idx;
            if (idx == argc) {
                cwd_ = cur_dir;
                return;
            }
            continue;
        }

        if (eq_ci(argv[idx], "?") || eq_ci(argv[idx], "help")) {
            print_dir_help(cur_dir);
            return;
        }

        const ResolvedEntry entry = resolve_dir_entry(cur_dir, argv[idx], true);
        if (entry.ambiguous) {
            write_fmt("Ambiguous command '%s'\r\n", argv[idx]);
            return;
        }
        if (entry.kind == EntryKind::None) {
            // Backward-compatible shorthand: 'settings brightness <auto|10..100>' or 'settings button-sounds <on|off>'
            if (cur_dir == DirId::SettingsBrightness || cur_dir == DirId::SettingsButtonSounds) {
                execute_set(cur_dir, argc - idx, argv + idx, now_us, persist);
                return;
            }
            write_fmt("Unknown command '%s'. Type 'help'.\r\n", argv[idx]);
            return;
        }

        if (entry.kind == EntryKind::SubDir) {
            cur_dir = entry.subdir_target;
            ++idx;
            if (idx == argc) {
                // Non-leaf command without a leaf action changes current working directory!
                cwd_ = cur_dir;
                return;
            }
            continue;
        }

        if (entry.kind == EntryKind::Field) {
            // Shorthand e.g. 'settings sounds volume get' or 'settings sounds volume set 80'
            const char* field_name = entry.name;
            ++idx;
            if (idx == argc || starts_with_ci("get", argv[idx])) {
                const char* f_argv[1] = {field_name};
                execute_get(cur_dir, 1, f_argv);
                return;
            }
            if (starts_with_ci("set", argv[idx]) && idx + 1 < argc) {
                const char* val_tok = argv[idx + 1];
                if (std::strcmp(val_tok, "=") == 0 && idx + 2 < argc) {
                    val_tok = argv[idx + 2];
                }
                const char* s_argv[3] = {field_name, "=", val_tok};
                execute_set(cur_dir, 3, s_argv, now_us, persist);
                return;
            }
            const char* val_tok = argv[idx];
            if (std::strcmp(val_tok, "=") == 0 && idx + 1 < argc) {
                val_tok = argv[idx + 1];
            }
            const char* s_argv[3] = {field_name, "=", val_tok};
            execute_set(cur_dir, 3, s_argv, now_us, persist);
            return;
        }

        // EntryKind::Command
        dispatch_dir_command(cur_dir, entry.name, argc - idx - 1, argv + idx + 1, now_us, persist);
        return;
    }
}

void TtyCli::dispatch_dir_command(DirId dir,
                                  const char* cmd,
                                  int argc,
                                  const char* const* argv,
                                  uint64_t now_us,
                                  bool persist) {
    if (eq_ci(cmd, "help")) {
        print_dir_help(dir);
        return;
    }
    if (eq_ci(cmd, "watch")) {
        mode_ = CliMode::Watch;
        last_watch_us_ = now_us;
        ctx_.io.write_str("Watch mode active (press 'q' to exit):\r\n");
        print_watch_line();
        return;
    }
    if (eq_ci(cmd, "get")) {
        execute_get(dir, argc, argv);
        return;
    }
    if (eq_ci(cmd, "set")) {
        execute_set(dir, argc, argv, now_us, persist);
        return;
    }
    if (dir == DirId::Buttons) {
        cmd_buttons(cmd, argc, argv, now_us);
    } else if (dir == DirId::Alarm && eq_ci(cmd, "trigger")) {
        cmd_alarm_trigger(now_us);
    } else if (dir == DirId::Settings && eq_ci(cmd, "export")) {
        cmd_export();
    } else if (dir == DirId::Settings && eq_ci(cmd, "import")) {
        mode_ = CliMode::Import;
        ctx_.io.write_str("Paste configuration commands (empty line or '.' to finish):\r\n");
    } else if (dir == DirId::SettingsSounds) {
        cmd_sounds_action(cmd, argc, argv, now_us);
    } else if (dir == DirId::SettingsNightMode && eq_ci(cmd, "switch")) {
        cmd_nightmode_switch(argc, argv);
    } else if (dir == DirId::System) {
        cmd_system(cmd);
    }
}

void TtyCli::execute_get(DirId dir, int argc, const char* const* argv) {
    if (dir == DirId::Settings && argc == 0) {
        // Print summary of all settings subdirectories
        const DirId subdirs[] = {
            DirId::SettingsBrightness,
            DirId::SettingsButtonSounds,
            DirId::SettingsSounds,
            DirId::SettingsNightMode,
        };
        for (DirId sd : subdirs) {
            write_fmt("[%s] ", dir_path(sd));
            execute_get(sd, 0, nullptr);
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
                ctx_.io.write_str(" ");
            }
            print_field_value(dir, f.name, true);
            first = false;
        }
        ctx_.io.write_str("\r\n");
        return;
    }

    bool amb = false;
    const FieldSpec* f = resolve_field(dir, argv[0], false, amb);
    if (amb) {
        write_fmt("Ambiguous field '%s'\r\n", argv[0]);
        return;
    }
    if (f == nullptr) {
        write_fmt("Unknown field '%s'\r\n", argv[0]);
        return;
    }
    print_field_value(dir, f->name, true);
    ctx_.io.write_str("\r\n");
}

bool TtyCli::print_field_value(DirId dir, const char* field, bool include_name) {
    if (include_name) {
        write_fmt("%s=", field);
    }

    if (dir == DirId::Clock) {
        if (eq_ci(field, "time")) {
            drivers::DateTime dt{};
            if (!ctx_.clock.get_time(dt)) {
                ctx_.io.write_str("INVALID");
            } else {
                write_fmt("%02d:%02d:%02d", dt.hour, dt.minute, dt.second);
            }
            return true;
        }
        if (eq_ci(field, "format")) {
            ctx_.io.write_str(ctx_.config.time_format == TimeFormat::Hour12 ? "12" : "24");
            return true;
        }
        if (eq_ci(field, "hourly-bell")) {
            ctx_.io.write_str(ctx_.config.hourly_chime_enabled ? "on" : "off");
            return true;
        }
    } else if (dir == DirId::Alarm) {
        const Alarm& a = ctx_.config.alarm0;
        if (eq_ci(field, "enabled")) {
            ctx_.io.write_str(a.enabled ? "on" : "off");
            return true;
        }
        if (eq_ci(field, "time")) {
            write_fmt("%02u:%02u", a.hour, a.minute);
            return true;
        }
        if (eq_ci(field, "sound")) {
            write_fmt("%s", SoundService::melody_name(ctx_.config.alarm_melody_index));
            return true;
        }
        if (eq_ci(field, "days")) {
            ctx_.io.write_str(days_mask_name(a.weekday_mask));
            return true;
        }
    } else if (dir == DirId::Date) {
        drivers::DateTime dt{};
        const bool ok = ctx_.clock.get_time(dt);
        if (eq_ci(field, "date")) {
            if (!ok) {
                ctx_.io.write_str("INVALID");
            } else {
                write_fmt("%04d-%02d-%02d", dt.year, dt.month, dt.day);
            }
            return true;
        }
        if (eq_ci(field, "weekday")) {
            if (!ok) {
                ctx_.io.write_str("INVALID");
            } else {
                write_fmt("%d", dt.weekday);
            }
            return true;
        }
    } else if (dir == DirId::Temperature) {
        const bool is_f = (ctx_.config.temp_unit == TempUnit::Fahrenheit);
        if (eq_ci(field, "temperature")) {
            float temp_c = 0.0f;
            if (!ctx_.clock.get_temperature_c(temp_c)) {
                ctx_.io.write_str("INVALID");
            } else {
                const float val = is_f ? (temp_c * 9.0f / 5.0f + 32.0f) : temp_c;
                write_fmt("%.2f", static_cast<double>(val));
            }
            return true;
        }
        if (eq_ci(field, "unit")) {
            ctx_.io.write_str(is_f ? "F" : "C");
            return true;
        }
    } else if (dir == DirId::SettingsBrightness) {
        if (eq_ci(field, "mode")) {
            ctx_.io.write_str(ctx_.config.brightness_mode == BrightnessMode::Auto ? "auto" : "manual");
            return true;
        }
        if (eq_ci(field, "level")) {
            write_fmt("%u", ctx_.config.brightness_percent);
            return true;
        }
    } else if (dir == DirId::SettingsButtonSounds) {
        if (eq_ci(field, "enabled")) {
            ctx_.io.write_str(ctx_.config.button_sound_enabled ? "on" : "off");
            return true;
        }
    } else if (dir == DirId::SettingsSounds) {
        if (eq_ci(field, "volume")) {
            write_fmt("%u", ctx_.config.alarm_volume_percent);
            return true;
        }
        if (eq_ci(field, "sound")) {
            ctx_.io.write_str(SoundService::melody_name(ctx_.config.alarm_melody_index));
            return true;
        }
    } else if (dir == DirId::SettingsNightMode) {
        if (eq_ci(field, "enabled")) {
            ctx_.io.write_str(ctx_.config.night_mode.enabled ? "on" : "off");
            return true;
        }
        if (eq_ci(field, "start")) {
            write_fmt("%02u:%02u", ctx_.config.night_mode.start_hour, ctx_.config.night_mode.start_minute);
            return true;
        }
        if (eq_ci(field, "end")) {
            write_fmt("%02u:%02u", ctx_.config.night_mode.end_hour, ctx_.config.night_mode.end_minute);
            return true;
        }
        if (eq_ci(field, "override")) {
            const char* ov = "auto";
            if (ctx_.night_mode.override_mode() == NightOverride::ForceOn) {
                ov = "on";
            } else if (ctx_.night_mode.override_mode() == NightOverride::ForceOff) {
                ov = "off";
            }
            ctx_.io.write_str(ov);
            return true;
        }
        if (eq_ci(field, "active")) {
            ctx_.io.write_str(ctx_.night_mode.is_active() ? "yes" : "no");
            return true;
        }
    }
    return false;
}

void TtyCli::execute_set(DirId dir, int argc, const char* const* argv, uint64_t now_us, bool persist) {
    if (argc == 0) {
        ctx_.io.write_str("Usage: set <field>=<value>\r\n");
        return;
    }

    bool time_changed = false;
    drivers::DateTime dt{};
    if (!ctx_.clock.get_time(dt)) {
        dt = drivers::DateTime{2026, 1, 1, 4, 12, 0, 0};
    }

    int i = 0;
    while (i < argc) {
        if (std::strcmp(argv[i], "=") == 0) {
            ++i;
            continue;
        }

        // Check if argv[i] is a field name in 'dir'
        bool amb = false;
        const FieldSpec* f = resolve_field(dir, argv[i], true, amb);
        if (amb) {
            write_fmt("Ambiguous field '%s'\r\n", argv[i]);
            return;
        }

        if (f != nullptr) {
            ++i;
            if (i < argc && std::strcmp(argv[i], "=") == 0) {
                ++i;
            }
            if (i >= argc) {
                write_fmt("Missing value for field '%s'\r\n", f->name);
                return;
            }
            if (!set_field_value(dir, f->name, argv[i], now_us, time_changed, dt)) {
                return;
            }
            ++i;
            continue;
        }

        // Positional value fallback for single-field or convenience commands
        // (e.g., 'date set 2026-11-29', 'temperature set F', 'settings brightness set auto|70',
        //  'settings button-sounds set on')
        const char* val = argv[i++];
        if (dir == DirId::Date) {
            if (!set_field_value(dir, "date", val, now_us, time_changed, dt)) {
                return;
            }
        } else if (dir == DirId::Temperature) {
            if (!set_field_value(dir, "unit", val, now_us, time_changed, dt)) {
                return;
            }
        } else if (dir == DirId::SettingsBrightness) {
            if (starts_with_ci("auto", val) || starts_with_ci("manual", val)) {
                if (!set_field_value(dir, "mode", val, now_us, time_changed, dt)) {
                    return;
                }
            } else {
                ctx_.config.brightness_mode = BrightnessMode::Manual;
                if (!set_field_value(dir, "level", val, now_us, time_changed, dt)) {
                    return;
                }
            }
        } else if (dir == DirId::SettingsButtonSounds) {
            if (!set_field_value(dir, "enabled", val, now_us, time_changed, dt)) {
                return;
            }
        } else {
            write_fmt("Unknown field '%s'\r\n", val);
            return;
        }
    }

    if (time_changed) {
        ctx_.clock.set_time(dt);
    }
    apply_and_save(persist);
}

bool TtyCli::set_field_value(DirId dir,
                             const char* field,
                             const char* val,
                             uint64_t now_us,
                             bool& time_changed,
                             drivers::DateTime& dt) {
    (void)now_us;
    if (dir == DirId::Clock) {
        if (eq_ci(field, "time")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid time '%s'\r\n", val);
                return false;
            }
            dt.hour = h;
            dt.minute = m;
            dt.second = s;
            time_changed = true;
            return true;
        }
        if (eq_ci(field, "format")) {
            if (eq_ci(val, "24") || eq_ci(val, "24h")) {
                ctx_.config.time_format = TimeFormat::Hour24;
                return true;
            }
            if (eq_ci(val, "12") || eq_ci(val, "12h") || starts_with_ci("am/pm", val)) {
                ctx_.config.time_format = TimeFormat::Hour12;
                return true;
            }
            write_fmt("Invalid format '%s'\r\n", val);
            return false;
        }
        if (eq_ci(field, "hourly-bell")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid hourly-bell '%s'\r\n", val);
                return false;
            }
            ctx_.config.hourly_chime_enabled = b;
            return true;
        }
    } else if (dir == DirId::Alarm) {
        if (eq_ci(field, "enabled")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid enabled '%s'\r\n", val);
                return false;
            }
            ctx_.config.alarm0.enabled = b;
            return true;
        }
        if (eq_ci(field, "time")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid time '%s'\r\n", val);
                return false;
            }
            ctx_.config.alarm0.hour = static_cast<uint8_t>(h);
            ctx_.config.alarm0.minute = static_cast<uint8_t>(m);
            return true;
        }
        if (eq_ci(field, "sound")) {
            uint8_t mel = 0;
            if (!parse_melody_id(val, mel)) {
                write_fmt("Invalid sound '%s'\r\n", val);
                return false;
            }
            ctx_.config.alarm_melody_index = mel;
            return true;
        }
        if (eq_ci(field, "days")) {
            uint8_t mask = 0;
            if (!parse_days_mask(val, mask)) {
                write_fmt("Invalid days '%s'\r\n", val);
                return false;
            }
            ctx_.config.alarm0.weekday_mask = mask;
            return true;
        }
    } else if (dir == DirId::Date) {
        if (eq_ci(field, "date")) {
            int y = 0, m = 0, d = 0;
            if (std::sscanf(val, "%d-%d-%d", &y, &m, &d) != 3) {
                write_fmt("Invalid date '%s'\r\n", val);
                return false;
            }
            dt.year = y;
            dt.month = m;
            dt.day = d;
            dt.weekday = drivers::compute_weekday(y, m, d);
            if (!drivers::is_valid_datetime(dt)) {
                write_fmt("Invalid calendar date '%s'\r\n", val);
                return false;
            }
            time_changed = true;
            return true;
        }
    } else if (dir == DirId::Temperature) {
        if (eq_ci(field, "unit")) {
            if (starts_with_ci("celsius", val)) {
                ctx_.config.temp_unit = TempUnit::Celsius;
                return true;
            }
            if (starts_with_ci("fahrenheit", val)) {
                ctx_.config.temp_unit = TempUnit::Fahrenheit;
                return true;
            }
            write_fmt("Invalid unit '%s'\r\n", val);
            return false;
        }
    } else if (dir == DirId::SettingsBrightness) {
        if (eq_ci(field, "mode")) {
            if (starts_with_ci("auto", val)) {
                ctx_.config.brightness_mode = BrightnessMode::Auto;
                return true;
            }
            if (starts_with_ci("manual", val)) {
                ctx_.config.brightness_mode = BrightnessMode::Manual;
                return true;
            }
            write_fmt("Invalid mode '%s' (use auto or manual)\r\n", val);
            return false;
        }
        if (eq_ci(field, "level")) {
            uint8_t pct = 50;
            if (!parse_percent_step(val, pct)) {
                write_fmt("Invalid level '%s' (use 10..100 step 10)\r\n", val);
                return false;
            }
            ctx_.config.brightness_percent = pct;
            return true;
        }
    } else if (dir == DirId::SettingsButtonSounds) {
        if (eq_ci(field, "enabled")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid enabled '%s'\r\n", val);
                return false;
            }
            ctx_.config.button_sound_enabled = b;
            return true;
        }
    } else if (dir == DirId::SettingsSounds) {
        if (eq_ci(field, "volume")) {
            uint8_t pct = 80;
            if (!parse_percent_step(val, pct)) {
                write_fmt("Invalid volume '%s' (use 10..100 step 10)\r\n", val);
                return false;
            }
            ctx_.config.alarm_volume_percent = pct;
            return true;
        }
        if (eq_ci(field, "sound")) {
            uint8_t mel = 0;
            if (!parse_melody_id(val, mel)) {
                write_fmt("Invalid sound '%s'\r\n", val);
                return false;
            }
            ctx_.config.alarm_melody_index = mel;
            return true;
        }
    } else if (dir == DirId::SettingsNightMode) {
        if (eq_ci(field, "enabled")) {
            bool b = false;
            if (!parse_on_off(val, b)) {
                write_fmt("Invalid enabled '%s'\r\n", val);
                return false;
            }
            ctx_.config.night_mode.enabled = b;
            return true;
        }
        if (eq_ci(field, "start")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid start '%s'\r\n", val);
                return false;
            }
            ctx_.config.night_mode.start_hour = static_cast<uint8_t>(h);
            ctx_.config.night_mode.start_minute = static_cast<uint8_t>(m);
            return true;
        }
        if (eq_ci(field, "end")) {
            int h = 0, m = 0, s = 0;
            bool hs = false;
            if (!parse_hhmm_or_hhmmss(val, h, m, s, hs)) {
                write_fmt("Invalid end '%s'\r\n", val);
                return false;
            }
            ctx_.config.night_mode.end_hour = static_cast<uint8_t>(h);
            ctx_.config.night_mode.end_minute = static_cast<uint8_t>(m);
            return true;
        }
        if (eq_ci(field, "override")) {
            const char* sw_argv[1] = {val};
            cmd_nightmode_switch(1, sw_argv);
            return true;
        }
    }
    return false;
}

void TtyCli::cmd_buttons(const char* cmd, int argc, const char* const* argv, uint64_t now_us) {
    if (eq_ci(cmd, "interactive")) {
        mode_ = CliMode::InteractiveButtons;
        ctx_.io.write_str("Interactive mode: 1/2/3=Click (Back/Next/Select), !/@/#=LongPress, q=Exit\r\n");
        return;
    }
    if (argc < 1) {
        ctx_.io.write_str("Missing button (1=Back, 2=Next, 3=Select)\r\n");
        return;
    }
    drivers::Button btn{};
    if (!parse_button_id(argv[0], btn)) {
        write_fmt("Invalid button '%s'\r\n", argv[0]);
        return;
    }
    if (eq_ci(cmd, "press")) {
        inject_button_sequence(btn, false, now_us);
    } else if (eq_ci(cmd, "longpress")) {
        inject_button_sequence(btn, true, now_us);
    }
}

void TtyCli::cmd_alarm_trigger(uint64_t now_us) {
    ctx_.alarm.trigger_now(now_us);
    ctx_.io.write_str("Alarm triggered.\r\n");
}

void TtyCli::cmd_sounds_action(const char* cmd, int argc, const char* const* argv, uint64_t now_us) {
    if (eq_ci(cmd, "list")) {
        for (uint8_t i = 0; i < SoundService::kMelodyCount; ++i) {
            write_fmt("  %u: %s\r\n", static_cast<unsigned>(i + 1u), SoundService::melody_name(i));
        }
        return;
    }
    if (eq_ci(cmd, "play")) {
        if (argc < 1) {
            ctx_.io.write_str("Usage: play <1..8|name>\r\n");
            return;
        }
        uint8_t mel = 0;
        if (!parse_melody_id(argv[0], mel)) {
            write_fmt("Invalid sound '%s'\r\n", argv[0]);
            return;
        }
        ctx_.sound.play_melody_preview(mel, now_us);
        const char* env_str = "duty";
        if (ctx_.sound.envelope_mode() == EnvelopeMode::None) {
            env_str = "none";
        } else if (ctx_.sound.envelope_mode() == EnvelopeMode::BurstGate) {
            env_str = "burst";
        }
        write_fmt("Playing %u: %s (vol=%u%%, env=%s)\r\n",
                  static_cast<unsigned>(mel + 1u),
                  SoundService::melody_name(mel),
                  static_cast<unsigned>(ctx_.sound.volume_percent()),
                  env_str);
        return;
    }
    if (eq_ci(cmd, "stop")) {
        ctx_.sound.stop_all();
        ctx_.io.write_str("Sound stopped.\r\n");
        return;
    }
    if (eq_ci(cmd, "diag")) {
        if (argc < 1) {
            ctx_.io.write_str(
                "Usage:\r\n"
                "  diag dc <ms>\r\n"
                "  diag tone <freq_hz> <duty_pct> <ms>\r\n"
                "  diag burst <freq_hz> <duty_pct> <on_ms> <off_ms> <count>\r\n"
                "  diag sweep <start_hz> <end_hz> <duty_pct> <ms>\r\n"
                "  diag env <none|duty|burst>\r\n"
                "  diag suite <freq|duty|burst|move>\r\n");
            return;
        }
        const char* sub = argv[0];
        if (eq_ci(sub, "dc")) {
            uint16_t ms = 0;
            if (argc < 2 || !parse_u16_range(argv[1], 1, 5000, ms)) {
                ctx_.io.write_str("Usage: diag dc <1..5000 ms>\r\n");
                return;
            }
            ctx_.sound.diag_dc(ms, now_us);
            write_fmt("Diag DC high: %u ms\r\n", ms);
            return;
        }
        if (eq_ci(sub, "tone")) {
            uint16_t freq = 0;
            uint16_t duty = 0;
            uint16_t ms = 0;
            if (argc < 4 || !parse_u16_range(argv[1], 200, 50000, freq) ||
                !parse_u16_range(argv[2], 1, 100, duty) ||
                !parse_u16_range(argv[3], 1, 5000, ms)) {
                ctx_.io.write_str("Usage: diag tone <200..50000 hz> <1..100 pct> <1..5000 ms>\r\n");
                return;
            }
            ctx_.sound.diag_tone(freq, static_cast<uint8_t>(duty), ms, now_us);
            write_fmt("Diag tone: %u Hz @ %u%% for %u ms\r\n", freq, duty, ms);
            return;
        }
        if (eq_ci(sub, "burst")) {
            uint16_t freq = 0;
            uint16_t duty = 0;
            uint16_t on_ms = 0;
            uint16_t off_ms = 0;
            uint16_t count = 0;
            if (argc < 6 || !parse_u16_range(argv[1], 200, 50000, freq) ||
                !parse_u16_range(argv[2], 1, 100, duty) ||
                !parse_u16_range(argv[3], 1, 2000, on_ms) ||
                !parse_u16_range(argv[4], 0, 2000, off_ms) ||
                !parse_u16_range(argv[5], 1, 8, count)) {
                ctx_.io.write_str("Usage: diag burst <freq_hz> <duty_pct> <on_ms> <off_ms> <1..8>\r\n");
                return;
            }
            ctx_.sound.diag_burst(freq, static_cast<uint8_t>(duty), on_ms, off_ms,
                                  static_cast<uint8_t>(count), now_us);
            write_fmt("Diag burst: %u Hz @ %u%% (%u ms on / %u ms off x%u)\r\n",
                      freq, duty, on_ms, off_ms, count);
            return;
        }
        if (eq_ci(sub, "sweep")) {
            uint16_t start_hz = 0;
            uint16_t end_hz = 0;
            uint16_t duty = 0;
            uint16_t ms = 0;
            if (argc < 5 || !parse_u16_range(argv[1], 200, 50000, start_hz) ||
                !parse_u16_range(argv[2], 200, 50000, end_hz) ||
                !parse_u16_range(argv[3], 1, 100, duty) ||
                !parse_u16_range(argv[4], 1, 5000, ms)) {
                ctx_.io.write_str("Usage: diag sweep <start_hz> <end_hz> <duty_pct> <ms>\r\n");
                return;
            }
            ctx_.sound.diag_sweep(start_hz, end_hz, static_cast<uint8_t>(duty), ms, now_us);
            write_fmt("Diag sweep: %u -> %u Hz @ %u%% over %u ms\r\n", start_hz, end_hz, duty, ms);
            return;
        }
        if (eq_ci(sub, "env")) {
            if (argc < 2) {
                ctx_.io.write_str("Usage: diag env <none|duty|burst>\r\n");
                return;
            }
            if (eq_ci(argv[1], "none")) {
                ctx_.sound.set_envelope_mode(EnvelopeMode::None);
            } else if (eq_ci(argv[1], "duty")) {
                ctx_.sound.set_envelope_mode(EnvelopeMode::DutyRamp);
            } else if (eq_ci(argv[1], "burst")) {
                ctx_.sound.set_envelope_mode(EnvelopeMode::BurstGate);
            } else {
                write_fmt("Invalid envelope mode '%s' (use none|duty|burst)\r\n", argv[1]);
                return;
            }
            write_fmt("Envelope mode set to %s\r\n", argv[1]);
            return;
        }
        if (eq_ci(sub, "suite")) {
            if (argc < 2 || !ctx_.sound.diag_suite(argv[1], now_us)) {
                ctx_.io.write_str("Usage: diag suite <freq|duty|burst|move>\r\n");
                return;
            }
            if (eq_ci(argv[1], "freq")) {
                ctx_.io.write_str("Diag suite freq: 1600..3000 Hz (200 Hz steps, 80ms @ 50%)\r\n");
            } else if (eq_ci(argv[1], "duty")) {
                ctx_.io.write_str("Diag suite duty: 50,40,30,25,20,15,10,5% @ 2400 Hz (120ms)\r\n");
            } else if (eq_ci(argv[1], "burst")) {
                ctx_.io.write_str("Diag suite burst: 20/40, 40/80, 80/120 ms @ 2400 Hz (50%)\r\n");
            } else {
                ctx_.io.write_str("Diag suite move: const 2400, up 2000->2500, down 2500->2000, alt 2150/2450\r\n");
            }
            return;
        }
        write_fmt("Unknown diag subcommand '%s'\r\n", sub);
    }
}

void TtyCli::cmd_nightmode_switch(int argc, const char* const* argv) {
    if (argc < 1) {
        ctx_.io.write_str("Usage: switch <on|off|auto>\r\n");
        return;
    }
    if (starts_with_ci("auto", argv[0])) {
        ctx_.night_mode.set_override(NightOverride::Auto);
    } else {
        bool b = false;
        if (!parse_on_off(argv[0], b)) {
            write_fmt("Invalid switch mode '%s'\r\n", argv[0]);
            return;
        }
        ctx_.night_mode.set_override(b ? NightOverride::ForceOn : NightOverride::ForceOff);
    }
    notify_ui();
}

void TtyCli::cmd_system(const char* cmd) {
    if (eq_ci(cmd, "about")) {
        ctx_.io.write_str("Waveshare Pico-Clock-Green Firmware (RP2040, C++17 cooperative runtime)\r\n");
    } else if (eq_ci(cmd, "version")) {
        write_fmt("%s v%s (%s %s)\r\n", ctx_.firmware_name, ctx_.firmware_version, __DATE__, __TIME__);
    } else if (eq_ci(cmd, "reboot")) {
        ctx_.io.write_str("Rebooting...\r\n");
        ctx_.io.reboot();
    }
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
    write_fmt("/temperature set unit=%s\r\n",
              ctx_.config.temp_unit == TempUnit::Fahrenheit ? "F" : "C");
    write_fmt("/settings brightness set mode=%s level=%u\r\n",
              ctx_.config.brightness_mode == BrightnessMode::Auto ? "auto" : "manual",
              ctx_.config.brightness_percent);
    write_fmt("/settings button-sounds set enabled=%s\r\n",
              ctx_.config.button_sound_enabled ? "on" : "off");
    write_fmt("/settings sounds set volume=%u sound=%u\r\n",
              ctx_.config.alarm_volume_percent,
              static_cast<unsigned>(ctx_.config.alarm_melody_index + 1u));
    write_fmt("/settings nightmode set enabled=%s start=%02u:%02u end=%02u:%02u\r\n",
              ctx_.config.night_mode.enabled ? "on" : "off",
              ctx_.config.night_mode.start_hour,
              ctx_.config.night_mode.start_minute,
              ctx_.config.night_mode.end_hour,
              ctx_.config.night_mode.end_minute);
}

void TtyCli::print_dir_help(DirId dir) {
    write_fmt("Context: %s\r\n", dir == DirId::Root ? "/" : dir_path(dir));
    for (const auto& sd : kSubDirs) {
        if (sd.parent == dir) {
            write_fmt("  %-16s (dir)\r\n", sd.name);
        }
    }
    for (const auto& cmd : kCommands) {
        if (cmd.dir == dir) {
            write_fmt("  %-16s (cmd)\r\n", cmd.name);
        }
    }
    for (const auto& f : kFields) {
        if (f.dir == dir) {
            write_fmt("  %-16s (%s)\r\n", f.name, f.writable ? "field rw" : "field ro");
        }
    }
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
