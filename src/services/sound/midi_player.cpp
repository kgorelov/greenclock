#include "services/sound/midi_player.hpp"

namespace services {

bool MidiPlayer::load(const uint8_t* data, size_t size, uint64_t now_us) {
    reset();

    SmfHeader header{};
    uint16_t parsed_tracks = 0;
    if (!SmfReader::parse_file(data, size, header, tracks_.data(), kMaxTracks, parsed_tracks)) {
        return false;
    }

    midi_data_ = data;
    midi_size_ = size;
    track_count_ = parsed_tracks;
    ppqn_ = header.ppqn;
    loaded_ = true;

    init_playback_state(now_us);
    return true;
}

void MidiPlayer::reset() {
    midi_data_ = nullptr;
    midi_size_ = 0;
    loaded_ = false;
    track_count_ = 0;
    ppqn_ = 480;
    tempo_us_per_qn_ = 500'000;
    anchor_tick_ = 0;
    anchor_us_ = 0;
    for (auto& tr : tracks_) {
        tr = TrackCursor{};
    }
    voice_pool_.reset();
}

void MidiPlayer::init_playback_state(uint64_t start_us) {
    tempo_us_per_qn_ = 500'000;
    anchor_tick_ = 0;
    anchor_us_ = start_us;
    voice_pool_.reset();

    for (uint16_t i = 0; i < track_count_; ++i) {
        tracks_[i].pos = 0;
        tracks_[i].next_tick = 0;
        tracks_[i].running_status = 0;
        tracks_[i].ended = false;
        SmfReader::prime_track(tracks_[i]);
    }
}

bool MidiPlayer::all_tracks_ended() const {
    for (uint16_t i = 0; i < track_count_; ++i) {
        if (!tracks_[i].ended) {
            return false;
        }
    }
    return true;
}

void MidiPlayer::advance_tracks(uint64_t now_us) {
    // Bound event catch-up per tick to avoid long CPU spikes after stalls.
    for (uint16_t guard = 0; guard < 128; ++guard) {
        int next_idx = -1;
        uint64_t min_tick = UINT64_MAX;
        for (uint16_t i = 0; i < track_count_; ++i) {
            if (!tracks_[i].ended && tracks_[i].next_tick < min_tick) {
                min_tick = tracks_[i].next_tick;
                next_idx = static_cast<int>(i);
            }
        }
        if (next_idx < 0) {
            break;
        }

        const uint64_t dt_ticks = (min_tick >= anchor_tick_) ? (min_tick - anchor_tick_) : 0ULL;
        const uint64_t event_us = anchor_us_ + (dt_ticks * tempo_us_per_qn_) / ppqn_;
        if (event_us > now_us) {
            break;
        }

        anchor_tick_ = min_tick;
        anchor_us_ = event_us;

        TrackCursor& tr = tracks_[static_cast<size_t>(next_idx)];
        const MidiEvent ev = SmfReader::read_next_event(tr);
        if (ev.type == MidiEventType::Tempo) {
            tempo_us_per_qn_ = ev.tempo_us_per_qn;
        } else if (ev.type != MidiEventType::None && ev.type != MidiEventType::EndOfTrack) {
            voice_pool_.apply_event(ev, event_us);
        }
        if (!tr.ended) {
            SmfReader::prime_track(tr);
        }
    }
}

MidiSynthOutput MidiPlayer::process(uint64_t now_us, bool loop) {
    MidiSynthOutput out{};
    if (!loaded_) {
        out.finished = true;
        return out;
    }

    for (int pass = 0; pass < 2; ++pass) {
        advance_tracks(now_us);
        voice_pool_.expire_finished(now_us);

        if (!all_tracks_ended() || voice_pool_.any_active()) {
            return voice_pool_.synthesize(now_us, noise_rng_);
        }
        if (!loop || pass > 0) {
            out.finished = true;
            return out;
        }
        init_playback_state(now_us);
    }

    out.finished = true;
    return out;
}

}  // namespace services
