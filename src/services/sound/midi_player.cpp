#include "services/sound/midi_player.hpp"

#include <algorithm>
#include <cstring>

namespace services {

namespace {

uint16_t read_be16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t read_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

bool read_vlq(const uint8_t* data, size_t len, size_t& pos, uint32_t& out) {
    uint32_t value = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (pos >= len) {
            return false;
        }
        const uint8_t byte = data[pos++];
        value = (value << 7) | (byte & 0x7Fu);
        if ((byte & 0x80u) == 0) {
            out = value;
            return true;
        }
    }
    return false;
}

uint8_t midi_event_data_bytes(uint8_t status_hi) {
    switch (status_hi) {
        case 0xC0:
        case 0xD0:
            return 1;
        case 0x80:
        case 0x90:
        case 0xA0:
        case 0xB0:
        case 0xE0:
            return 2;
        default:
            return 0;
    }
}

}  // namespace

bool MidiPlayer::load(const uint8_t* data, size_t size, uint64_t now_us) {
    reset();
    if (data == nullptr || size < 14) {
        return false;
    }
    if (std::memcmp(data, "MThd", 4) != 0) {
        return false;
    }

    const uint32_t header_len = read_be32(data + 4);
    if (header_len < 6 || (8u + header_len) > size) {
        return false;
    }

    const uint16_t format = read_be16(data + 8);
    const uint16_t num_tracks = read_be16(data + 10);
    const uint16_t division = read_be16(data + 12);
    if ((format != 0 && format != 1) || num_tracks == 0 || (division & 0x8000u) != 0 || division == 0) {
        return false;
    }

    size_t offset = 8u + header_len;
    uint16_t parsed_tracks = 0;
    while (offset + 8 <= size && parsed_tracks < kMaxTracks) {
        const uint32_t chunk_len = read_be32(data + offset + 4);
        offset += 8;
        if (offset + chunk_len > size) {
            return false;
        }
        if (std::memcmp(data + offset - 8, "MTrk", 4) == 0) {
            TrackCursor& tr = tracks_[parsed_tracks++];
            tr.data = data + offset;
            tr.length = chunk_len;
        }
        offset += chunk_len;
    }

    if (parsed_tracks == 0) {
        return false;
    }

    midi_data_ = data;
    midi_size_ = size;
    track_count_ = parsed_tracks;
    ppqn_ = division;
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
    for (auto& v : voices_) {
        v = ActiveVoice{};
    }
}

void MidiPlayer::init_playback_state(uint64_t start_us) {
    tempo_us_per_qn_ = 500'000;
    anchor_tick_ = 0;
    anchor_us_ = start_us;

    for (size_t ch = 0; ch < kNumChannels; ++ch) {
        channels_[ch] = ChannelState{};
        if (ch == 1) {
            channels_[ch].patch = PatchId::LeadPulse;
        } else if (ch == 2) {
            channels_[ch].patch = PatchId::SynthBass;
        } else if (ch == 9) {
            channels_[ch].patch = PatchId::DrumKick;
        }
    }
    for (auto& v : voices_) {
        v = ActiveVoice{};
    }

    for (uint16_t i = 0; i < track_count_; ++i) {
        tracks_[i].pos = 0;
        tracks_[i].next_tick = 0;
        tracks_[i].running_status = 0;
        tracks_[i].ended = false;
        prime_track(tracks_[i]);
    }
}

bool MidiPlayer::prime_track(TrackCursor& track) {
    if (track.ended || track.pos >= track.length) {
        track.ended = true;
        return false;
    }
    uint32_t delta = 0;
    if (!read_vlq(track.data, track.length, track.pos, delta)) {
        track.ended = true;
        return false;
    }
    track.next_tick += delta;
    return true;
}

void MidiPlayer::process_track_event(TrackCursor& track, uint64_t event_us) {
    if (track.pos >= track.length) {
        track.ended = true;
        return;
    }

    uint8_t status = track.data[track.pos];
    if ((status & 0x80u) != 0) {
        ++track.pos;
        if (status < 0xF0u) {
            track.running_status = status;
        } else if (status == 0xF0u || status == 0xF7u) {
            track.running_status = 0;
        }
    } else {
        if (track.running_status == 0) {
            track.ended = true;
            return;
        }
        status = track.running_status;
    }

    if (status == 0xFFu) {
        if (track.pos >= track.length) {
            track.ended = true;
            return;
        }
        const uint8_t meta_type = track.data[track.pos++];
        uint32_t meta_len = 0;
        if (!read_vlq(track.data, track.length, track.pos, meta_len) ||
            track.pos + meta_len > track.length) {
            track.ended = true;
            return;
        }
        if (meta_type == 0x2Fu) {
            track.ended = true;
        } else if (meta_type == 0x51u && meta_len == 3) {
            const uint8_t* p = track.data + track.pos;
            const uint32_t us = (static_cast<uint32_t>(p[0]) << 16) |
                                (static_cast<uint32_t>(p[1]) << 8) |
                                static_cast<uint32_t>(p[2]);
            tempo_us_per_qn_ = std::max<uint32_t>(us, 10'000u);
        }
        track.pos += meta_len;
        return;
    }

    if (status == 0xF0u || status == 0xF7u) {
        uint32_t sysex_len = 0;
        if (!read_vlq(track.data, track.length, track.pos, sysex_len) ||
            track.pos + sysex_len > track.length) {
            track.ended = true;
            return;
        }
        track.pos += sysex_len;
        return;
    }

    const uint8_t hi = static_cast<uint8_t>(status & 0xF0u);
    const uint8_t ch = static_cast<uint8_t>(status & 0x0Fu);
    const uint8_t n_data = midi_event_data_bytes(hi);
    if (n_data == 0 || track.pos + n_data > track.length) {
        track.ended = true;
        return;
    }

    const uint8_t d0 = track.data[track.pos++];
    const uint8_t d1 = (n_data > 1) ? track.data[track.pos++] : 0;

    switch (hi) {
        case 0x80:
            release_note(ch, d0, event_us);
            break;
        case 0x90:
            if (d1 == 0) {
                release_note(ch, d0, event_us);
            } else {
                trigger_note(ch, d0, d1, event_us);
            }
            break;
        case 0xB0:
            if (d0 == 1) {
                channels_[ch].modulation = d1;
            } else if (d0 == 7) {
                channels_[ch].volume = d1;
            } else if (d0 == 120 || d0 == 123) {
                release_channel(ch, event_us);
            }
            break;
        case 0xC0:
            channels_[ch].patch = patch_from_gm_program(d0, ch);
            break;
        case 0xE0: {
            const int32_t raw = (static_cast<int32_t>(d1 & 0x7Fu) << 7) |
                                static_cast<int32_t>(d0 & 0x7Fu);
            const int32_t centered = raw - 8192;
            channels_[ch].pitch_bend_cents = static_cast<int16_t>((centered * 200) / 8192);
            update_channel_pitch(ch);
            break;
        }
        default:
            break;
    }
}

void MidiPlayer::trigger_note(uint8_t channel, uint8_t note, uint8_t velocity, uint64_t event_us) {
    const bool is_drum = (channel == 9);
    const PatchId patch_id = is_drum ? patch_from_gm_drum(note) : channels_[channel].patch;
    const SynthPatch& patch = get_synth_patch(patch_id);

    int slot = -1;
    // Reuse exact same active note if already sounding
    for (size_t i = 0; i < kMaxVoices; ++i) {
        if (voices_[i].active && voices_[i].channel == channel && voices_[i].note == note) {
            slot = static_cast<int>(i);
            break;
        }
    }
    // Otherwise find free slot
    if (slot < 0) {
        for (size_t i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) {
                slot = static_cast<int>(i);
                break;
            }
        }
    }
    // Otherwise steal oldest released slot, or oldest lowest-priority slot
    if (slot < 0) {
        uint64_t oldest_us = UINT64_MAX;
        uint8_t lowest_prio = 255;
        for (size_t i = 0; i < kMaxVoices; ++i) {
            const uint8_t prio = get_synth_patch(voices_[i].patch).priority;
            if (voices_[i].released && voices_[i].start_us < oldest_us) {
                oldest_us = voices_[i].start_us;
                slot = static_cast<int>(i);
            } else if (slot < 0 || (!voices_[slot].released && prio < lowest_prio)) {
                lowest_prio = prio;
                slot = static_cast<int>(i);
            }
        }
    }
    if (slot < 0) {
        slot = 0;
    }

    ActiveVoice& v = voices_[static_cast<size_t>(slot)];
    v.active = true;
    v.is_drum = is_drum;
    v.released = false;
    v.channel = channel;
    v.note = note;
    v.velocity = velocity;
    v.patch = patch_id;
    v.base_freq_hz = is_drum ? patch.sweep_start_hz
                             : midi_note_to_freq_hz(note,
                                                    channels_[channel].pitch_bend_cents,
                                                    true);
    v.start_us = event_us;
    v.release_us = 0;
}

void MidiPlayer::release_note(uint8_t channel, uint8_t note, uint64_t event_us) {
    if (channel == 9) {
        return;  // Drums are one-shot transients
    }
    for (auto& v : voices_) {
        if (v.active && !v.released && v.channel == channel && v.note == note) {
            v.released = true;
            v.release_us = event_us;
        }
    }
}

void MidiPlayer::release_channel(uint8_t channel, uint64_t event_us) {
    for (auto& v : voices_) {
        if (v.active && !v.released && v.channel == channel) {
            v.released = true;
            v.release_us = event_us;
        }
    }
}

void MidiPlayer::update_channel_pitch(uint8_t channel) {
    if (channel == 9) {
        return;
    }
    const int16_t bend = channels_[channel].pitch_bend_cents;
    for (auto& v : voices_) {
        if (v.active && !v.is_drum && v.channel == channel) {
            v.base_freq_hz = midi_note_to_freq_hz(v.note, bend, true);
        }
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

int MidiPlayer::select_voice(uint64_t now_us) const {
    // 1. Short drum transients take immediate priority over melodic notes.
    int best_drum = -1;
    uint8_t best_drum_prio = 0;
    for (size_t i = 0; i < kMaxVoices; ++i) {
        const ActiveVoice& v = voices_[i];
        if (!v.active || !v.is_drum) {
            continue;
        }
        const uint8_t prio = get_synth_patch(v.patch).priority;
        if (best_drum < 0 || prio > best_drum_prio ||
            (prio == best_drum_prio && v.start_us > voices_[static_cast<size_t>(best_drum)].start_us)) {
            best_drum = static_cast<int>(i);
            best_drum_prio = prio;
        }
    }
    if (best_drum >= 0) {
        return best_drum;
    }

    // 2. Collect held lead/harmony vs bass voices.
    std::array<int, kMaxVoices> lead_indices{};
    size_t lead_count = 0;
    int best_bass = -1;

    for (size_t i = 0; i < kMaxVoices; ++i) {
        const ActiveVoice& v = voices_[i];
        if (!v.active || v.is_drum || v.released) {
            continue;
        }
        const SynthPatch& patch = get_synth_patch(v.patch);
        if (patch.is_bass) {
            if (best_bass < 0 || v.start_us > voices_[static_cast<size_t>(best_bass)].start_us) {
                best_bass = static_cast<int>(i);
            }
        } else {
            lead_indices[lead_count++] = static_cast<int>(i);
        }
    }

    // Order lead voices by highest priority, then lower channel, then higher pitch.
    for (size_t i = 1; i < lead_count; ++i) {
        const int key = lead_indices[i];
        const ActiveVoice& vk = voices_[static_cast<size_t>(key)];
        const uint8_t pk = get_synth_patch(vk.patch).priority;
        size_t j = i;
        while (j > 0) {
            const ActiveVoice& vj = voices_[static_cast<size_t>(lead_indices[j - 1])];
            const uint8_t pj = get_synth_patch(vj.patch).priority;
            const bool higher = (pk > pj) ||
                                (pk == pj && vk.channel < vj.channel) ||
                                (pk == pj && vk.channel == vj.channel && vk.base_freq_hz > vj.base_freq_hz);
            if (!higher) {
                break;
            }
            lead_indices[j] = lead_indices[j - 1];
            --j;
        }
        lead_indices[j] = key;
    }

    if (lead_count > 0 && best_bass >= 0) {
        // Time-slice multiplex: Lead owns 0..43 ms of every 64 ms cycle, Bass owns 44..63 ms.
        // Anchored to the primary lead note start so t=0 always begins cleanly on the Lead.
        const uint64_t anchor = voices_[static_cast<size_t>(lead_indices[0])].start_us;
        const uint64_t elapsed_ms = (now_us >= anchor) ? ((now_us - anchor) / 1000ULL) : 0ULL;
        if ((elapsed_ms % 64ULL) >= 44ULL) {
            return best_bass;
        }
    }

    if (lead_count > 0) {
        if (lead_count == 1) {
            return lead_indices[0];
        }
        // Classic chiptune chord arpeggio across simultaneous lead/harmony notes (32 ms per note)
        const uint64_t anchor = voices_[static_cast<size_t>(lead_indices[0])].start_us;
        const uint64_t elapsed_ms = (now_us >= anchor) ? ((now_us - anchor) / 1000ULL) : 0ULL;
        const size_t arp_idx = static_cast<size_t>((elapsed_ms / 32ULL) % lead_count);
        return lead_indices[arp_idx];
    }

    if (best_bass >= 0) {
        return best_bass;
    }

    // 3. Otherwise allow newest releasing voice tail to fade out smoothly.
    int best_release = -1;
    for (size_t i = 0; i < kMaxVoices; ++i) {
        const ActiveVoice& v = voices_[i];
        if (!v.active) {
            continue;
        }
        if (best_release < 0 || v.release_us > voices_[static_cast<size_t>(best_release)].release_us) {
            best_release = static_cast<int>(i);
        }
    }
    return best_release;
}

MidiSynthOutput MidiPlayer::process(uint64_t now_us, bool loop) {
    MidiSynthOutput out{};
    if (!loaded_) {
        out.finished = true;
        return out;
    }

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
        process_track_event(tr, event_us);
        if (!tr.ended) {
            prime_track(tr);
        }
    }

    // Expire completed drums and finished release tails.
    for (auto& v : voices_) {
        if (!v.active) {
            continue;
        }
        const SynthPatch& patch = get_synth_patch(v.patch);
        const uint64_t elapsed_us = (now_us >= v.start_us) ? (now_us - v.start_us) : 0ULL;
        if (patch.env.max_duration_ms > 0 &&
            elapsed_us >= static_cast<uint64_t>(patch.env.max_duration_ms) * 1000ULL) {
            v.active = false;
            continue;
        }
        if (v.released) {
            const uint64_t rel_us = (now_us >= v.release_us) ? (now_us - v.release_us) : 0ULL;
            if (rel_us >= static_cast<uint64_t>(patch.env.release_ms) * 1000ULL) {
                v.active = false;
            }
        }
    }

    if (all_tracks_ended()) {
        bool any_active = false;
        for (const auto& v : voices_) {
            if (v.active) {
                any_active = true;
                break;
            }
        }
        if (!any_active) {
            if (loop) {
                init_playback_state(now_us);
                return process(now_us, false);
            }
            out.finished = true;
            return out;
        }
    }

    const int selected = select_voice(now_us);
    if (selected < 0) {
        return out;
    }

    const ActiveVoice& v = voices_[static_cast<size_t>(selected)];
    const SynthPatch& patch = get_synth_patch(v.patch);
    const uint64_t elapsed_us = (now_us >= v.start_us) ? (now_us - v.start_us) : 0ULL;
    const uint64_t rel_us = (v.released && now_us >= v.release_us) ? (now_us - v.release_us) : 0ULL;

    const uint16_t env_q8 = evaluate_patch_envelope_q8(patch, elapsed_us, v.released, rel_us);
    if (env_q8 == 0 && v.released) {
        return out;
    }

    const uint32_t freq_hz = evaluate_patch_freq_hz(
        patch, v.base_freq_hz, elapsed_us, channels_[v.channel].modulation, noise_rng_);
    const uint8_t duty = evaluate_patch_duty(patch, freq_hz, elapsed_us);

    // Map MIDI velocity (1..127) and channel volume (0..127) to [10..100] voice scale.
    const uint32_t ch_vol = channels_[v.channel].volume;
    const uint32_t scaled = (static_cast<uint32_t>(v.velocity) * ch_vol * 100u) / (127u * 127u);
    const uint8_t voice_vol = static_cast<uint8_t>(std::clamp<uint32_t>(scaled, 15u, 100u));

    out.active = true;
    out.freq_hz = freq_hz;
    out.nominal_duty = duty;
    out.voice_volume_pct = voice_vol;
    out.env_q8 = env_q8;
    out.voice_elapsed_us = elapsed_us;
    return out;
}

}  // namespace services
