#include "cli/line_editor.hpp"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "services/tty_cli.hpp"

namespace cli {

LineEditor::LineEditor(services::ITtyIo& io) : io_(io) {}

void LineEditor::clear_line() {
    line_len_ = 0;
    line_buf_[0] = '\0';
}

void LineEditor::reset_escape_state() {
    esc_state_ = EscState::None;
}

void LineEditor::append_text(std::string_view text) {
    for (char ch : text) {
        if (line_len_ + 1 >= kLineCapacity) {
            break;
        }
        line_buf_[line_len_++] = ch;
        char echo[2] = {ch, '\0'};
        io_.write_str(echo);
    }
    line_buf_[line_len_] = '\0';
}

LineEvent LineEditor::process_char(int ch, bool enable_interactive_features) {
    if (enable_interactive_features && handle_escape_char(ch)) {
        return LineEvent::None;
    }

    if (ch == '\t' && enable_interactive_features) {
        history_pos_ = -1;
        line_buf_[line_len_] = '\0';
        return LineEvent::TabComplete;
    }

    if (ch == '\r' || ch == '\n') {
        io_.write_str("\r\n");
        line_buf_[line_len_] = '\0';
        history_pos_ = -1;
        saved_draft_len_ = 0;
        esc_state_ = EscState::None;
        return LineEvent::Submit;
    }

    if (ch == 0x08 || ch == 0x7F) {
        if (line_len_ > 0) {
            --line_len_;
            line_buf_[line_len_] = '\0';
            history_pos_ = -1;
            io_.write_str("\b \b");
        }
        return LineEvent::None;
    }

    if (ch == 0x03) {  // Ctrl+C
        io_.write_str("^C\r\n");
        clear_line();
        history_pos_ = -1;
        saved_draft_len_ = 0;
        esc_state_ = EscState::None;
        return LineEvent::Interrupt;
    }

    if (ch >= 0x20 && ch < 0x7F && line_len_ + 1 < kLineCapacity) {
        history_pos_ = -1;
        line_buf_[line_len_++] = static_cast<char>(ch);
        line_buf_[line_len_] = '\0';
        char echo[2] = {static_cast<char>(ch), '\0'};
        io_.write_str(echo);
    }
    return LineEvent::None;
}

bool LineEditor::handle_escape_char(int ch) {
    if (esc_state_ == EscState::Esc) {
        if (ch == '[' || ch == 'O') {
            esc_state_ = EscState::Csi;
            return true;
        }
        esc_state_ = (ch == 0x1B) ? EscState::Esc : EscState::None;
        return true;
    }

    if (esc_state_ == EscState::Csi) {
        // Eat parameter/intermediate bytes (e.g. '3' in ESC [ 3 ~) until final byte [0x40..0x7E].
        if (ch >= 0x20 && ch < 0x40) {
            return true;
        }
        esc_state_ = EscState::None;
        if (ch == 'A') {
            recall_history(+1);
        } else if (ch == 'B') {
            recall_history(-1);
        }
        return true;
    }

    if (ch == 0x1B) {
        esc_state_ = EscState::Esc;
        return true;
    }
    return false;
}

void LineEditor::push_history(const char* line) {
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

void LineEditor::recall_history(int delta) {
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
        return;
    }

    if (delta < 0 && history_pos_ >= 0) {
        --history_pos_;
        if (history_pos_ < 0) {
            replace_line(saved_draft_, saved_draft_len_);
        } else {
            const char* entry = history_[static_cast<size_t>(history_pos_)].data();
            replace_line(entry, std::strlen(entry));
        }
    }
}

void LineEditor::replace_line(const char* text, size_t len) {
    for (size_t i = 0; i < line_len_; ++i) {
        io_.write_str("\b \b");
    }
    const size_t copy_len = (len < kLineCapacity) ? len : (kLineCapacity - 1);
    if (copy_len > 0) {
        std::memcpy(line_buf_, text, copy_len);
    }
    line_buf_[copy_len] = '\0';
    line_len_ = copy_len;
    if (copy_len > 0) {
        io_.write_str(line_buf_);
    }
}

}  // namespace cli
