#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "services/sound/smf_reader.hpp"
#include "services/sound/voice_pool.hpp"

namespace services {

/**
 * Zero-allocation MIDI sequencer orchestrating SmfReader and VoicePool.
 */
class MidiPlayer {
public:
    static constexpr size_t kMaxTracks = 8;

    bool load(const uint8_t* data, size_t size, uint64_t now_us);
    void reset();
    MidiSynthOutput process(uint64_t now_us, bool loop);

    bool is_loaded() const { return loaded_; }
    uint16_t track_count() const { return track_count_; }
    uint16_t ppqn() const { return ppqn_; }

private:
    void init_playback_state(uint64_t start_us);
    void advance_tracks(uint64_t now_us);
    bool all_tracks_ended() const;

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
    VoicePool voice_pool_{};
};

}  // namespace services
