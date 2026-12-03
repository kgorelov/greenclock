#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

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
 * Zero-allocation Standard MIDI File (Format 0/1) parser, multi-track
 * sequencer, and monophonic chiptune voice multiplexer.
 */
class MidiPlayer {
public:
    static constexpr size_t kMaxTracks = 8;
    static constexpr size_t kMaxVoices = 8;
    static constexpr size_t kNumChannels = 16;

    bool load(const uint8_t* data, size_t size, uint64_t now_us);
    void reset();
    MidiSynthOutput process(uint64_t now_us, bool loop);

    bool is_loaded() const { return loaded_; }
    uint16_t track_count() const { return track_count_; }
    uint16_t ppqn() const { return ppqn_; }

private:
    struct TrackCursor {
        const uint8_t* data = nullptr;
        size_t length = 0;
        size_t pos = 0;
        uint64_t next_tick = 0;
        uint8_t running_status = 0;
        bool ended = true;
    };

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

    void init_playback_state(uint64_t start_us);
    bool prime_track(TrackCursor& track);
    void process_track_event(TrackCursor& track, uint64_t event_us);
    void trigger_note(uint8_t channel, uint8_t note, uint8_t velocity, uint64_t event_us);
    void release_note(uint8_t channel, uint8_t note, uint64_t event_us);
    void release_channel(uint8_t channel, uint64_t event_us);
    void update_channel_pitch(uint8_t channel);
    bool all_tracks_ended() const;
    int select_voice(uint64_t now_us) const;

    const uint8_t* midi_data_ = nullptr;
    size_t midi_size_ = 0;
    bool loaded_ = false;
    uint16_t track_count_ = 0;
    uint16_t ppqn_ = 480;
    uint32_t tempo_us_per_qn_ = 500'000;
    uint64_t anchor_tick_ = 0;
    uint64_t anchor_us_ = 0;
    uint32_t noise_rng_ = 0x13579BDFu;

    std::array<TrackCursor, kMaxTracks> tracks_{};
    std::array<ChannelState, kNumChannels> channels_{};
    std::array<ActiveVoice, kMaxVoices> voices_{};
};

}  // namespace services
