#include "cli/sound_lab.hpp"

#include <algorithm>
#include <array>

#include "domain/string_utils.hpp"

namespace cli {

namespace {

constexpr size_t kMaxSynthTokens = 64;

int note_letter_semitone(char ch) {
    switch (ch) {
        case 'C':
        case 'c':
            return 0;
        case 'D':
        case 'd':
            return 2;
        case 'E':
        case 'e':
            return 4;
        case 'F':
        case 'f':
            return 5;
        case 'G':
        case 'g':
            return 7;
        case 'A':
        case 'a':
            return 9;
        case 'B':
        case 'b':
            return 11;
        default:
            return -1;
    }
}

class SmfWriter {
public:
    SmfWriter(uint8_t* buf, size_t cap) : buf_(buf), cap_(cap) {}

    bool put_u8(uint8_t v) {
        if (pos_ >= cap_) {
            return false;
        }
        buf_[pos_++] = v;
        return true;
    }

    bool put_u16_be(uint16_t v) {
        return put_u8(static_cast<uint8_t>((v >> 8) & 0xFF)) &&
               put_u8(static_cast<uint8_t>(v & 0xFF));
    }

    bool put_u32_be(uint32_t v) {
        return put_u16_be(static_cast<uint16_t>((v >> 16) & 0xFFFF)) &&
               put_u16_be(static_cast<uint16_t>(v & 0xFFFF));
    }

    void patch_u32_be(size_t offset, uint32_t v) {
        if (offset + 4 <= cap_) {
            buf_[offset + 0] = static_cast<uint8_t>((v >> 24) & 0xFF);
            buf_[offset + 1] = static_cast<uint8_t>((v >> 16) & 0xFF);
            buf_[offset + 2] = static_cast<uint8_t>((v >> 8) & 0xFF);
            buf_[offset + 3] = static_cast<uint8_t>(v & 0xFF);
        }
    }

    bool put_bytes(std::string_view s) {
        for (char ch : s) {
            if (!put_u8(static_cast<uint8_t>(ch))) {
                return false;
            }
        }
        return true;
    }

    bool put_vlq(uint32_t val) {
        uint8_t encoded[4]{};
        size_t n = 0;
        encoded[n++] = static_cast<uint8_t>(val & 0x7Fu);
        while ((val >>= 7) != 0) {
            encoded[n++] = static_cast<uint8_t>((val & 0x7Fu) | 0x80u);
        }
        while (n > 0) {
            if (!put_u8(encoded[--n])) {
                return false;
            }
        }
        return true;
    }

    size_t pos() const { return pos_; }

private:
    uint8_t* buf_;
    size_t cap_;
    size_t pos_ = 0;
};

}  // namespace

void SoundLab::set_default_note_ms(uint16_t ms) {
    default_note_ms_ = std::clamp<uint16_t>(ms, 10, 5000);
}

void SoundLab::set_default_velocity(uint8_t vel) {
    default_velocity_ = std::clamp<uint8_t>(vel, 1, 127);
}

bool SoundLab::parse_note_token(std::string_view token,
                                uint16_t default_ms,
                                bool& out_is_rest,
                                uint8_t& out_midi_note,
                                uint16_t& out_duration_ms) {
    if (token.empty()) {
        return false;
    }

    std::string_view note_part = token;
    out_duration_ms = default_ms;
    const size_t colon = token.find(':');
    if (colon != std::string_view::npos) {
        note_part = token.substr(0, colon);
        if (!domain::parse_u16_range(token.substr(colon + 1), 10, 10000, out_duration_ms)) {
            return false;
        }
    }

    if (note_part == "-" || domain::eq_ci(note_part, "r")) {
        out_is_rest = true;
        out_midi_note = 0;
        return true;
    }

    const int semitone = note_letter_semitone(note_part[0]);
    if (semitone < 0 || note_part.size() < 2) {
        return false;
    }

    size_t idx = 1;
    int accidental = 0;
    if (note_part[idx] == '#') {
        accidental = 1;
        ++idx;
    } else if (note_part[idx] == 'b' || note_part[idx] == 'B') {
        accidental = -1;
        ++idx;
    }

    int32_t octave = 0;
    if (!domain::parse_i32_range(note_part.substr(idx), -1, 9, octave)) {
        return false;
    }

    const int midi = (octave + 1) * 12 + semitone + accidental;
    if (midi < 0 || midi > 127) {
        return false;
    }

    out_is_rest = false;
    out_midi_note = static_cast<uint8_t>(midi);
    return true;
}

bool SoundLab::encode_smf_notes(services::PatchId patch,
                                const uint8_t* notes,
                                const uint16_t* durations_ms,
                                const bool* is_rest,
                                size_t count,
                                size_t& out_size) {
    uint8_t channel = 0;
    uint8_t program = 80;
    uint8_t drum_note = 36;
    services::patch_to_gm_target(patch, channel, program, drum_note);

    SmfWriter w(synth_smf_buf_.data(), synth_smf_buf_.size());
    bool ok = true;
    ok = ok && w.put_bytes("MThd") && w.put_u32_be(6) && w.put_u16_be(0) && w.put_u16_be(1) && w.put_u16_be(480);
    ok = ok && w.put_bytes("MTrk");
    const size_t track_len_offset = w.pos();
    ok = ok && w.put_u32_be(0);
    const size_t track_start = w.pos();

    // Tempo 480,000 us/qn @ 480 PPQN => exactly 1000 us (1 ms) per MIDI tick.
    ok = ok && w.put_vlq(0) && w.put_u8(0xFF) && w.put_u8(0x51) && w.put_u8(0x03) &&
         w.put_u8(0x07) && w.put_u8(0x53) && w.put_u8(0x00);

    if (channel != 9) {
        ok = ok && w.put_vlq(0) && w.put_u8(static_cast<uint8_t>(0xC0u | channel)) && w.put_u8(program);
    }

    uint32_t pending_rest_ms = 0;
    for (size_t i = 0; i < count && ok; ++i) {
        if (is_rest[i]) {
            pending_rest_ms += durations_ms[i];
            continue;
        }
        const uint8_t note = (channel == 9) ? drum_note : notes[i];
        ok = ok && w.put_vlq(pending_rest_ms) && w.put_u8(static_cast<uint8_t>(0x90u | channel)) &&
             w.put_u8(note) && w.put_u8(default_velocity_);
        pending_rest_ms = 0;
        ok = ok && w.put_vlq(durations_ms[i]) && w.put_u8(static_cast<uint8_t>(0x80u | channel)) &&
             w.put_u8(note) && w.put_u8(0);
    }

    ok = ok && w.put_vlq(pending_rest_ms) && w.put_u8(0xFF) && w.put_u8(0x2F) && w.put_u8(0x00);
    if (!ok) {
        return false;
    }
    w.patch_u32_be(track_len_offset, static_cast<uint32_t>(w.pos() - track_start));
    out_size = w.pos();
    return true;
}

bool SoundLab::play_note_tokens(const std::string_view* tokens,
                                size_t count,
                                uint64_t now_us,
                                services::SoundService& sound,
                                CliWriter& out) {
    if (count == 0) {
        out.write("Error: usage: play <note[:ms]|-[:ms] ...>\r\n");
        return false;
    }
    if (count > kMaxSynthTokens) {
        out.fmt("Error: too many note tokens (max %u).\r\n", static_cast<unsigned>(kMaxSynthTokens));
        return false;
    }

    std::array<uint8_t, kMaxSynthTokens> notes{};
    std::array<uint16_t, kMaxSynthTokens> durations{};
    std::array<bool, kMaxSynthTokens> rests{};
    bool any_note = false;
    uint32_t total_ms = 0;

    for (size_t i = 0; i < count; ++i) {
        if (!parse_note_token(tokens[i], default_note_ms_, rests[i], notes[i], durations[i])) {
            out.fmt("Error: invalid note token '%.*s'.\r\n",
                    static_cast<int>(tokens[i].size()),
                    tokens[i].data());
            return false;
        }
        any_note = any_note || !rests[i];
        total_ms += durations[i];
    }

    if (!any_note) {
        out.write("Error: sequence contains only rests.\r\n");
        return false;
    }

    size_t smf_size = 0;
    if (!encode_smf_notes(active_patch_, notes.data(), durations.data(), rests.data(), count, smf_size)) {
        out.write("Error: failed to encode synth SMF buffer.\r\n");
        return false;
    }

    if (!sound.play_preview_midi(synth_smf_buf_.data(), smf_size, now_us)) {
        out.write("Error: failed to start synth playback.\r\n");
        return false;
    }

    const auto& patch = services::get_synth_patch(active_patch_);
    out.fmt("Playing %u tokens on patch '%s' (%lu ms).\r\n",
            static_cast<unsigned>(count),
            patch.name,
            static_cast<unsigned long>(total_ms));
    return true;
}

bool SoundLab::play_patch_audition(services::PatchId patch,
                                   uint64_t now_us,
                                   services::SoundService& sound) {
    uint8_t channel = 0;
    uint8_t program = 80;
    uint8_t default_note = 69;
    services::patch_to_gm_target(patch, channel, program, default_note);

    std::array<uint8_t, 3> notes{};
    std::array<uint16_t, 3> durs{};
    std::array<bool, 3> rests{false, false, false};

    if (channel == 9) {
        notes = {default_note, default_note, default_note};
        durs = {180, 180, 220};
    } else if (services::get_synth_patch(patch).is_bass) {
        notes = {36, 43, 48};
        durs = {170, 170, 280};
    } else {
        notes = {60, 64, 67};
        durs = {150, 150, 260};
    }

    size_t smf_size = 0;
    if (!encode_smf_notes(patch, notes.data(), durs.data(), rests.data(), notes.size(), smf_size)) {
        return false;
    }
    return sound.play_preview_midi(synth_smf_buf_.data(), smf_size, now_us);
}

void SoundLab::begin_midi_load() {
    midi_hex_len_ = 0;
    midi_odd_nibble_ = false;
    midi_hi_nibble_ = 0;
    midi_paste_error_ = false;
}

bool SoundLab::is_hex_separator(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' ||
           ch == ',' || ch == ':' || ch == ';';
}

int SoundLab::hex_nibble(char ch) {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return -1;
}

bool SoundLab::append_midi_hex(std::string_view chunk, CliWriter& out) {
    if (midi_paste_error_) {
        return false;
    }
    for (size_t i = 0; i < chunk.size(); ++i) {
        const char ch = chunk[i];
        if (is_hex_separator(ch)) {
            continue;
        }
        // Allow 0x / 0X prefix on a byte boundary when nothing is pending in the nibble buffer.
        if (!midi_odd_nibble_ && ch == '0' && (i + 1) < chunk.size() &&
            (chunk[i + 1] == 'x' || chunk[i + 1] == 'X')) {
            ++i;
            continue;
        }
        const int nib = hex_nibble(ch);
        if (nib < 0) {
            out.fmt("Error: invalid hex character '%c'.\r\n", ch);
            midi_paste_error_ = true;
            return false;
        }
        if (!midi_odd_nibble_) {
            midi_hi_nibble_ = static_cast<uint8_t>(nib);
            midi_odd_nibble_ = true;
            continue;
        }
        if (midi_hex_len_ >= midi_hex_buf_.size()) {
            out.fmt("Error: MIDI data exceeds %u byte buffer.\r\n",
                    static_cast<unsigned>(midi_hex_buf_.size()));
            midi_paste_error_ = true;
            return false;
        }
        midi_hex_buf_[midi_hex_len_++] = static_cast<uint8_t>((midi_hi_nibble_ << 4) | nib);
        midi_odd_nibble_ = false;
    }
    return true;
}

bool SoundLab::play_loaded_midi(uint64_t now_us,
                                services::SoundService& sound,
                                CliWriter& out) {
    if (midi_paste_error_) {
        return false;
    }
    if (midi_odd_nibble_) {
        out.write("Error: odd number of hex digits.\r\n");
        return false;
    }
    if (midi_hex_len_ == 0) {
        out.write("Error: empty MIDI hex data.\r\n");
        return false;
    }
    if (!sound.play_preview_midi(midi_hex_buf_.data(), midi_hex_len_, now_us)) {
        out.write("Error: invalid or unsupported SMF MIDI data.\r\n");
        return false;
    }
    out.fmt("Playing MIDI (%u bytes).\r\n", static_cast<unsigned>(midi_hex_len_));
    return true;
}

bool SoundLab::play_midi_inline_tokens(const std::string_view* tokens,
                                       size_t count,
                                       uint64_t now_us,
                                       services::SoundService& sound,
                                       CliWriter& out) {
    begin_midi_load();
    for (size_t i = 0; i < count; ++i) {
        if (!append_midi_hex(tokens[i], out)) {
            return false;
        }
    }
    return play_loaded_midi(now_us, sound, out);
}

}  // namespace cli
