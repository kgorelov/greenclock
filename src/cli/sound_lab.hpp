#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "cli/cli_parser.hpp"
#include "services/sound/sound_service.hpp"
#include "services/sound/synth_patch.hpp"

namespace cli {

class SoundLab {
public:
    static constexpr size_t kSynthSmfCapacity = 1024;
    static constexpr size_t kMidiHexCapacity = 4096;

    void set_active_patch(services::PatchId patch) { active_patch_ = patch; }
    services::PatchId active_patch() const { return active_patch_; }

    void set_default_note_ms(uint16_t ms);
    uint16_t default_note_ms() const { return default_note_ms_; }

    void set_default_velocity(uint8_t vel);
    uint8_t default_velocity() const { return default_velocity_; }

    bool play_note_tokens(const std::string_view* tokens,
                          size_t count,
                          uint64_t now_us,
                          services::SoundService& sound,
                          CliWriter& out);

    bool play_patch_audition(services::PatchId patch,
                             uint64_t now_us,
                             services::SoundService& sound);

    void begin_midi_load();
    bool append_midi_hex(std::string_view chunk, CliWriter& out);
    bool play_loaded_midi(uint64_t now_us,
                          services::SoundService& sound,
                          CliWriter& out);
    bool play_midi_inline_tokens(const std::string_view* tokens,
                                 size_t count,
                                 uint64_t now_us,
                                 services::SoundService& sound,
                                 CliWriter& out);

    size_t midi_byte_count() const { return midi_hex_len_; }
    bool has_midi_error() const { return midi_paste_error_; }

private:
    static bool parse_note_token(std::string_view token,
                                 uint16_t default_ms,
                                 bool& out_is_rest,
                                 uint8_t& out_midi_note,
                                 uint16_t& out_duration_ms);
    static bool is_hex_separator(char ch);
    static int hex_nibble(char ch);

    bool encode_smf_notes(services::PatchId patch,
                          const uint8_t* notes,
                          const uint16_t* durations_ms,
                          const bool* is_rest,
                          size_t count,
                          size_t& out_size);

    services::PatchId active_patch_ = services::PatchId::LeadSquare;
    uint16_t default_note_ms_ = 180;
    uint8_t default_velocity_ = 115;

    std::array<uint8_t, kSynthSmfCapacity> synth_smf_buf_{};
    std::array<uint8_t, kMidiHexCapacity> midi_hex_buf_{};
    size_t midi_hex_len_ = 0;
    bool midi_odd_nibble_ = false;
    uint8_t midi_hi_nibble_ = 0;
    bool midi_paste_error_ = false;
};

}  // namespace cli
