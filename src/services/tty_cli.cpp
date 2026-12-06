#include "services/tty_cli.hpp"

#include <cstring>

#include "cli/cli_completer.hpp"
#include "cli/cli_modes.hpp"
#include "cli/cli_parser.hpp"
#include "cli/cli_schema.hpp"
#include "domain/string_utils.hpp"

namespace services {

TtyCli::TtyCli(TtyContext ctx)
    : ctx_(ctx), writer_(ctx_.io), editor_(ctx_.io), sound_diag_(ctx_.sound) {
    ctx_.sound_lab = &sound_lab_;
}

void TtyCli::print_prompt() {
    writer_.fmt("[admin@GreenClock] %s> ", cli::dir_path(cwd_));
}

void TtyCli::process(uint64_t now_us) {
    if (mode_ == cli::CliMode::Watch && (now_us - last_watch_us_) >= kWatchIntervalUs) {
        last_watch_us_ = now_us;
        cli::print_watch_line(ctx_, writer_);
    }

    int ch = ctx_.io.read_char();
    while (ch >= 0) {
        switch (mode_) {
            case cli::CliMode::Command:
            case cli::CliMode::Import:
            case cli::CliMode::MidiHexPaste:
                handle_line_char(ch, now_us);
                break;
            case cli::CliMode::InteractiveButtons:
                if (!cli::handle_interactive_char(ch, now_us, ctx_, writer_)) {
                    mode_ = cli::CliMode::Command;
                    print_prompt();
                }
                break;
            case cli::CliMode::Watch:
                handle_watch_char(ch);
                break;
        }
        ch = ctx_.io.read_char();
    }
}

void TtyCli::handle_line_char(int ch, uint64_t now_us) {
    const cli::LineEvent ev = editor_.process_char(ch, mode_ == cli::CliMode::Command);
    if (ev == cli::LineEvent::TabComplete) {
        cli::apply_tab_completion(cwd_, editor_, writer_);
        return;
    }
    if (ev == cli::LineEvent::Interrupt) {
        if (mode_ == cli::CliMode::Import || mode_ == cli::CliMode::MidiHexPaste) {
            mode_ = cli::CliMode::Command;
        }
        print_prompt();
        return;
    }
    if (ev != cli::LineEvent::Submit) {
        return;
    }

    if (mode_ == cli::CliMode::Import) {
        handle_import_line(editor_.buffer(), now_us);
    } else if (mode_ == cli::CliMode::MidiHexPaste) {
        handle_midi_paste_line(editor_.buffer(), now_us);
    } else {
        if (editor_.length() > 0) {
            editor_.push_history(editor_.buffer());
            execute_line(editor_.buffer(), now_us, true);
        }
        if (mode_ == cli::CliMode::Command) {
            print_prompt();
        }
    }
    editor_.clear_line();
}

void TtyCli::handle_watch_char(int ch) {
    if (ch == 'q' || ch == 'Q' || ch == 0x03) {
        mode_ = cli::CliMode::Command;
        writer_.write("Exited watch mode.\r\n");
        print_prompt();
    }
}

void TtyCli::handle_import_line(const char* line, uint64_t now_us) {
    if (line[0] == '\0' || std::strcmp(line, ".") == 0) {
        mode_ = cli::CliMode::Command;
        ctx_.settings.save_and_apply(true);
        writer_.write("Import complete.\r\n");
        print_prompt();
        return;
    }
    execute_line(line, now_us, false);
}

void TtyCli::handle_midi_paste_line(const char* line, uint64_t now_us) {
    const std::string_view sv = domain::trim(line ? std::string_view(line) : std::string_view{});
    if (sv.empty() || sv == ".") {
        mode_ = cli::CliMode::Command;
        sound_lab_.play_loaded_midi(now_us, ctx_.sound, writer_);
        print_prompt();
        return;
    }
    sound_lab_.append_midi_hex(sv, writer_);
}

void TtyCli::execute_line(const char* line, uint64_t now_us, bool persist) {
    if (line == nullptr) {
        return;
    }

    std::string_view sv = domain::trim(line);
    if (sv.empty() || sv.front() == '#') {
        return;
    }

    DirId start_dir = cwd_;
    if (sv.front() == '/') {
        start_dir = DirId::Root;
        sv.remove_prefix(1);
        sv = domain::trim(sv);
        if (sv.empty()) {
            cwd_ = DirId::Root;
            return;
        }
    }

    const cli::TokenStream tokens = cli::tokenize_line(sv);
    if (tokens.count == 0) {
        return;
    }

    const cli::PathWalkResult walk = cli::walk_path_tokens(start_dir, tokens, tokens.count);
    if (walk.next_token == tokens.count) {
        cwd_ = walk.dir;
        return;
    }

    const std::string_view tok = tokens.items[walk.next_token];
    if (tok == "?" || domain::eq_ci(tok, "help")) {
        cli::print_dir_help(walk.dir, writer_);
        return;
    }

    const cli::ResolvedEntry entry = cli::resolve_dir_entry(walk.dir, tok, true);
    if (entry.ambiguous) {
        writer_.fmt("Ambiguous command '%.*s'\r\n", static_cast<int>(tok.size()), tok.data());
        return;
    }

    const std::string_view* rest = &tokens.items[walk.next_token + 1];
    const size_t rest_count = tokens.count - walk.next_token - 1;

    if (entry.kind == cli::EntryKind::None) {
        if (walk.dir == DirId::SettingsBrightness || walk.dir == DirId::SettingsButtonSounds) {
            if (cli::execute_set(ctx_, walk.dir, &tokens.items[walk.next_token], rest_count + 1, writer_)) {
                apply_and_save(persist);
            }
            return;
        }
        if (walk.dir == DirId::SystemSoundsSynth) {
            sound_lab_.play_note_tokens(&tokens.items[walk.next_token], rest_count + 1, now_us, ctx_.sound, writer_);
            return;
        }
        if (walk.dir == DirId::SystemSoundsMidi) {
            sound_lab_.play_midi_inline_tokens(&tokens.items[walk.next_token], rest_count + 1, now_us, ctx_.sound, writer_);
            return;
        }
        writer_.fmt("Unknown command '%.*s'. Type 'help'.\r\n", static_cast<int>(tok.size()), tok.data());
        return;
    }

    if (entry.kind == cli::EntryKind::Field) {
        execute_field_shorthand(walk.dir, entry.name, rest, rest_count, persist);
        return;
    }

    dispatch_dir_command(walk.dir, entry.name, rest, rest_count, now_us, persist);
}

void TtyCli::execute_field_shorthand(DirId dir,
                                     const char* field_name,
                                     const std::string_view* rest,
                                     size_t rest_count,
                                     bool persist) {
    if (rest_count == 0 || domain::starts_with_ci("get", rest[0])) {
        const std::string_view f_arg = field_name;
        cli::execute_get(ctx_, dir, &f_arg, 1, writer_);
        return;
    }

    size_t val_idx = 0;
    if (domain::starts_with_ci("set", rest[0]) && rest_count > 1) {
        val_idx = 1;
    }
    if (val_idx + 1 < rest_count && rest[val_idx] == "=") {
        ++val_idx;
    }
    const std::string_view s_args[3] = {field_name, "=", rest[val_idx]};
    if (cli::execute_set(ctx_, dir, s_args, 3, writer_)) {
        apply_and_save(persist);
    }
}

void TtyCli::dispatch_dir_command(DirId dir,
                                  std::string_view cmd,
                                  const std::string_view* args,
                                  size_t argc,
                                  uint64_t now_us,
                                  bool persist) {
    if (domain::eq_ci(cmd, "help")) {
        cli::print_dir_help(dir, writer_);
        return;
    }
    if (domain::eq_ci(cmd, "watch")) {
        mode_ = cli::CliMode::Watch;
        last_watch_us_ = now_us;
        writer_.write("Watch mode active (press 'q' to exit):\r\n");
        cli::print_watch_line(ctx_, writer_);
        return;
    }
    if (domain::eq_ci(cmd, "get")) {
        cli::execute_get(ctx_, dir, args, argc, writer_);
        return;
    }
    if (domain::eq_ci(cmd, "set")) {
        if (cli::execute_set(ctx_, dir, args, argc, writer_)) {
            if (dir != DirId::SystemSoundsSynth && dir != DirId::SystemSoundsPatch) {
                apply_and_save(persist);
            }
        }
        return;
    }
    if (dir == DirId::Buttons) {
        mode_ = cli::cmd_buttons(cmd, args, argc, now_us, ctx_, writer_);
    } else if (dir == DirId::Alarm && domain::eq_ci(cmd, "trigger")) {
        ctx_.alarm.trigger_now(now_us);
        writer_.write("Alarm triggered.\r\n");
    } else if (dir == DirId::Settings && domain::eq_ci(cmd, "export")) {
        cli::export_config(ctx_, writer_);
    } else if (dir == DirId::Settings && domain::eq_ci(cmd, "import")) {
        mode_ = cli::CliMode::Import;
        writer_.write("Paste configuration commands (empty line or '.' to finish):\r\n");
    } else if (dir == DirId::SettingsNightMode && domain::eq_ci(cmd, "switch")) {
        cli::cmd_nightmode_switch(args, argc, ctx_, writer_);
    } else if (dir == DirId::System) {
        cli::cmd_system(cmd, args, argc, ctx_, writer_);
    } else if (dir == DirId::SystemSounds) {
        cli::cmd_sounds_action(cmd, args, argc, now_us, ctx_, sound_diag_, writer_);
    } else if (dir == DirId::SystemSoundsSynth) {
        cli::cmd_synth_action(cmd, args, argc, now_us, ctx_, writer_);
    } else if (dir == DirId::SystemSoundsPatch) {
        cli::cmd_patch_action(cmd, args, argc, now_us, ctx_, writer_);
    } else if (dir == DirId::SystemSoundsMidi) {
        mode_ = cli::cmd_midi_action(cmd, args, argc, now_us, ctx_, writer_);
    }
}

void TtyCli::apply_and_save(bool persist) {
    ctx_.settings.save_and_apply(persist);
    if (ctx_.on_ui_changed != nullptr) {
        ctx_.on_ui_changed(ctx_.ui_user_data);
    }
}

}  // namespace services
