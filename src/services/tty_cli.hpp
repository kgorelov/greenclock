#pragma once

#include <cstdint>

#include "cli/cli_types.hpp"
#include "cli/line_editor.hpp"
#include "cli/sound_lab.hpp"
#include "services/sound/sound_diagnostics.hpp"

namespace services {

class ITtyIo {
public:
    /** Returns next character (0..255) or -1 if no input is available. */
    virtual int read_char() = 0;
    virtual void write_str(const char* text) = 0;
    virtual void reboot() = 0;
    virtual ~ITtyIo() = default;
};

using TtyContext = cli::CliServices;

/**
 * Non-blocking MikroTik-style USB serial CLI facade coordinating LineEditor,
 * CliParser/CliSchema, CliCompleter, and CliModes.
 */
class TtyCli {
public:
    using DirId = cli::DirId;

    explicit TtyCli(TtyContext ctx);

    void print_prompt();
    void process(uint64_t now_us);
    void execute_line(const char* line, uint64_t now_us, bool persist = true);

    DirId current_dir() const { return cwd_; }

private:
    static constexpr uint64_t kWatchIntervalUs = 1'000'000;

    void handle_line_char(int ch, uint64_t now_us);
    void handle_watch_char(int ch);
    void handle_import_line(const char* line, uint64_t now_us);
    void handle_midi_paste_line(const char* line, uint64_t now_us);
    void execute_field_shorthand(DirId dir,
                                 const char* field_name,
                                 const std::string_view* rest,
                                 size_t rest_count,
                                 bool persist);
    void dispatch_dir_command(DirId dir,
                              std::string_view cmd,
                              const std::string_view* args,
                              size_t argc,
                              uint64_t now_us,
                              bool persist);
    void apply_and_save(bool persist);

    TtyContext ctx_;
    cli::CliWriter writer_;
    cli::LineEditor editor_;
    SoundDiagnostics sound_diag_;
    cli::SoundLab sound_lab_;
    DirId cwd_ = DirId::Root;
    cli::CliMode mode_ = cli::CliMode::Command;
    uint64_t last_watch_us_ = 0;
};

}  // namespace services
