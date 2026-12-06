#include <cassert>
#include <cstdio>
#include <string>

#include "cli/cli_completer.hpp"
#include "cli/cli_parser.hpp"
#include "cli/cli_schema.hpp"
#include "cli/line_editor.hpp"
#include "services/tty_cli.hpp"

namespace {

class MockIo final : public services::ITtyIo {
public:
    int read_char() override { return -1; }
    void write_str(const char* text) override { tx += text; }
    void reboot() override {}
    std::string tx;
};

bool has_candidate(const cli::CompletionCandidates& cands, std::string_view name) {
    for (size_t i = 0; i < cands.count; ++i) {
        if (cands.names[i] == name) {
            return true;
        }
    }
    return false;
}

void test_tokenizer_and_prefix_resolution() {
    const cli::TokenStream ts = cli::tokenize_line("  /settings  bri set mode=auto # comment");
    assert(ts.count == 6);
    assert(ts.items[0] == "/settings");
    assert(ts.items[1] == "bri");
    assert(ts.items[2] == "set");
    assert(ts.items[3] == "mode");
    assert(ts.items[4] == "=");
    assert(ts.items[5] == "auto");

    // Ambiguous prefix 's' at Root matches 'settings' and 'system'
    const cli::ResolvedEntry amb = cli::resolve_dir_entry(cli::DirId::Root, "s", false);
    assert(amb.ambiguous);

    // Unambiguous prefix 'se' resolves to Settings
    const cli::ResolvedEntry se = cli::resolve_dir_entry(cli::DirId::Root, "se", false);
    assert(!se.ambiguous && se.kind == cli::EntryKind::SubDir && se.subdir_target == cli::DirId::Settings);

    // Path walking handles '..' and '/'
    const cli::TokenStream path_ts = cli::tokenize_line("bri .. alarm");
    const cli::PathWalkResult walk = cli::walk_path_tokens(cli::DirId::Settings, path_ts, path_ts.count);
    assert(walk.dir == cli::DirId::SettingsAlarm);
    assert(walk.next_token == 3);
}

void test_context_aware_completions_and_lcp() {
    // 1. Root empty line offers subdirs and commands
    auto c1 = cli::collect_completions(cli::DirId::Root, "");
    assert(has_candidate(c1, "clock"));
    assert(has_candidate(c1, "settings"));
    assert(has_candidate(c1, "watch"));

    // 2. Partial 'se' uniquely matches 'settings'
    auto c2 = cli::collect_completions(cli::DirId::Root, "se");
    assert(c2.count == 1 && c2.names[0] == "settings" && c2.partial == "se");

    // 3. Value completion after '='
    auto c3 = cli::collect_completions(cli::DirId::Root, "/settings brightness set mode=");
    assert(c3.count == 2);
    assert(has_candidate(c3, "auto"));
    assert(has_candidate(c3, "manual"));

    // 4. Diag nested completion under /system/sounds
    auto c4 = cli::collect_completions(cli::DirId::SystemSounds, "diag env ");
    assert(c4.count == 3);
    assert(has_candidate(c4, "none"));
    assert(has_candidate(c4, "duty"));
    assert(has_candidate(c4, "burst"));

    // 4b. Patch menu completion (patch names + 'all' on reset)
    auto c4b = cli::collect_completions(cli::DirId::SystemSoundsPatch, "select drum_");
    assert(c4b.count == 5);
    assert(has_candidate(c4b, "drum_kick"));
    assert(has_candidate(c4b, "drum_tom"));

    auto c4c = cli::collect_completions(cli::DirId::SystemSoundsPatch, "reset a");
    assert(c4c.count == 1 && c4c.names[0] == "all");

    auto c4d = cli::collect_completions(cli::DirId::System, "smps ");
    assert(c4d.count == 2);
    assert(has_candidate(c4d, "pfm"));
    assert(has_candidate(c4d, "pwm"));

    // 5. apply_tab_completion extends LCP on multiple matches and finishes unique match with space
    MockIo io;
    cli::CliWriter writer(io);
    cli::LineEditor ed(io);
    for (char ch : std::string("b")) {
        ed.process_char(ch, true);
    }
    // In Settings: 'brightness' and 'button-sounds' share prefix 'b' (no extension) -> lists both
    cli::apply_tab_completion(cli::DirId::Settings, ed, writer);
    assert(io.tx.find("brightness") != std::string::npos);
    assert(io.tx.find("button-sounds") != std::string::npos);

    ed.clear_line();
    for (char ch : std::string("bri")) {
        ed.process_char(ch, true);
    }
    cli::apply_tab_completion(cli::DirId::Settings, ed, writer);
    assert(ed.view() == "brightness ");
}

}  // namespace

int main() {
    test_tokenizer_and_prefix_resolution();
    test_context_aware_completions_and_lcp();

    std::printf("All CliCompleter and CliParser tests passed.\n");
    return 0;
}
