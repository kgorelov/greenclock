#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace services {
class ITtyIo;
}

namespace cli {

enum class LineEvent : uint8_t {
    None = 0,
    Submit,
    TabComplete,
    Interrupt,
};

/**
 * VT100/ANSI non-blocking serial line editor with a 10-entry command history
 * ring, draft preservation, backspace/Ctrl+C handling, and Tab hooks.
 */
class LineEditor {
public:
    static constexpr size_t kLineCapacity = 160;
    static constexpr size_t kHistoryCapacity = 10;

    explicit LineEditor(services::ITtyIo& io);

    LineEvent process_char(int ch, bool enable_interactive_features);

    const char* buffer() const { return line_buf_; }
    std::string_view view() const { return {line_buf_, line_len_}; }
    size_t length() const { return line_len_; }
    size_t capacity() const { return kLineCapacity; }

    void clear_line();
    void append_text(std::string_view text);
    void push_history(const char* line);
    void reset_escape_state();

    size_t history_count() const { return history_count_; }

private:
    enum class EscState : uint8_t {
        None = 0,
        Esc,
        Csi,
    };

    bool handle_escape_char(int ch);
    void recall_history(int delta);
    void replace_line(const char* text, size_t len);

    services::ITtyIo& io_;
    EscState esc_state_ = EscState::None;
    char line_buf_[kLineCapacity]{};
    size_t line_len_ = 0;
    std::array<std::array<char, kLineCapacity>, kHistoryCapacity> history_{};
    size_t history_count_ = 0;
    int history_pos_ = -1;
    char saved_draft_[kLineCapacity]{};
    size_t saved_draft_len_ = 0;
};

}  // namespace cli
