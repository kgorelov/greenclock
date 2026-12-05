#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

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

cli::LineEvent feed(cli::LineEditor& ed, const std::string& s, bool interactive = true) {
    cli::LineEvent last = cli::LineEvent::None;
    for (unsigned char c : s) {
        last = ed.process_char(c, interactive);
    }
    return last;
}

void test_editing_backspace_tab_and_ctrl_c() {
    MockIo io;
    cli::LineEditor ed(io);

    assert(feed(ed, "abx\x7f" "c") == cli::LineEvent::None);
    assert(ed.view() == "abc");

    assert(ed.process_char('\t', true) == cli::LineEvent::TabComplete);
    assert(ed.process_char('\t', false) == cli::LineEvent::None);

    assert(ed.process_char(0x03, true) == cli::LineEvent::Interrupt);
    assert(ed.length() == 0);
    assert(ed.view() == "");

    assert(feed(ed, "clock\r") == cli::LineEvent::Submit);
    assert(ed.view() == "clock");
    ed.clear_line();
    assert(ed.length() == 0);
}

void test_history_ring_and_draft_restore() {
    MockIo io;
    cli::LineEditor ed(io);

    // Blank & duplicate entries must not consume history slots.
    ed.push_history("   \t  ");
    assert(ed.history_count() == 0);

    for (int i = 1; i <= 12; ++i) {
        const std::string cmd = "cmd" + std::to_string(i);
        ed.push_history(cmd.c_str());
    }
    ed.push_history("cmd12");  // Consecutive duplicate ignored
    assert(ed.history_count() == cli::LineEditor::kHistoryCapacity);

    // Type a partial draft, press Up twice (cmd12 -> cmd11), then Down twice -> restores draft.
    feed(ed, "draft");
    feed(ed, "\x1b[A");
    assert(ed.view() == "cmd12");
    feed(ed, "\x1bOA");
    assert(ed.view() == "cmd11");
    feed(ed, "\x1b[B");
    assert(ed.view() == "cmd12");
    feed(ed, "\x1b[B");
    assert(ed.view() == "draft");

    // Ignored CSI (ESC [ 3 ~) does not corrupt buffer.
    feed(ed, "\x1b[3~");
    assert(ed.view() == "draft");

    // Pressing Up 20 times clamps at oldest retained entry (cmd3).
    for (int i = 0; i < 20; ++i) {
        feed(ed, "\x1b[A");
    }
    assert(ed.view() == "cmd3");
}

}  // namespace

int main() {
    test_editing_backspace_tab_and_ctrl_c();
    test_history_ring_and_draft_restore();

    std::printf("All LineEditor tests passed.\n");
    return 0;
}
