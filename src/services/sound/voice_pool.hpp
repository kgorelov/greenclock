#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "services/sound/smf_reader.hpp"
#include "services/sound/synth_patch.hpp"

namespace services {

struct MidiSynthOutput {
    bool active = false;
    bool finished = false;
    uint32_t freq_hz = 0;
    uint8_t nominal_duty = 0;
    uint8_t voice_volume_pct = 100;
    uint16_t env_q8 = 0;
    uint64_t voice_elapsed_us = 0;
};

/**
 * Polyphonic 8-voice pool + 16-channel MIDI state + monophonic chiptune
 * multiplexer (drum transient priority, lead/bass time-slicing, chord arpeggio).
 */
class VoicePool {
public:
    static constexpr size_t kMaxVoices = 8;
    static constexpr size_t kNumChannels = 16;

    void reset();
    void apply_event(const MidiEvent& ev, uint64_t event_us);
    void expire_finished(uint64_t now_us);
    bool any_active() const;

    MidiSynthOutput synthesize(uint64_t now_us, uint32_t& rng_state) const;

private:
    struct ChannelState {
        PatchId patch = PatchId::LeadSquare;
        uint8_t volume = 127;
        uint8_t modulation = 0;
        int16_t pitch_bend_cents = 0;
    };

    struct ActiveVoice {
        bool active = false;
        bool is_drum = false;
        bool released = false;
        uint8_t channel = 0;
        uint8_t note = 0;
        uint8_t velocity = 0;
        PatchId patch = PatchId::LeadSquare;
        uint16_t base_freq_hz = 0;
        uint64_t start_us = 0;
        uint64_t release_us = 0;
    };

    void trigger_note(uint8_t channel, uint8_t note, uint8_t velocity, uint64_t event_us);
    void release_note(uint8_t channel, uint8_t note, uint64_t event_us);
    void release_channel(uint8_t channel, uint64_t event_us);
    void update_channel_pitch(uint8_t channel);

    size_t allocate_voice_slot(uint8_t channel, uint8_t note) const;
    int select_voice(uint64_t now_us) const;
    int pick_drum_voice() const;
    int pick_melodic_voice(uint64_t now_us) const;
    int pick_release_tail() const;

    std::array<ChannelState, kNumChannels> channels_{};
    std::array<ActiveVoice, kMaxVoices> voices_{};
};

}  // namespace services
