#include "services/sound/voice_pool.hpp"

#include <algorithm>

namespace services {

void VoicePool::reset() {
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
}

void VoicePool::apply_event(const MidiEvent& ev, uint64_t event_us) {
    switch (ev.type) {
        case MidiEventType::NoteOff:
            release_note(ev.channel, ev.data0, event_us);
            break;
        case MidiEventType::NoteOn:
            trigger_note(ev.channel, ev.data0, ev.data1, event_us);
            break;
        case MidiEventType::ControlChange:
            if (ev.data0 == 1) {
                channels_[ev.channel].modulation = ev.data1;
            } else if (ev.data0 == 7) {
                channels_[ev.channel].volume = ev.data1;
            } else if (ev.data0 == 120 || ev.data0 == 123) {
                release_channel(ev.channel, event_us);
            }
            break;
        case MidiEventType::ProgramChange:
            channels_[ev.channel].patch = patch_from_gm_program(ev.data0, ev.channel);
            break;
        case MidiEventType::PitchBend: {
            const int32_t raw = (static_cast<int32_t>(ev.data1 & 0x7Fu) << 7) |
                                static_cast<int32_t>(ev.data0 & 0x7Fu);
            const int32_t centered = raw - 8192;
            channels_[ev.channel].pitch_bend_cents = static_cast<int16_t>((centered * 200) / 8192);
            update_channel_pitch(ev.channel);
            break;
        }
        case MidiEventType::None:
        case MidiEventType::Tempo:
        case MidiEventType::EndOfTrack:
            break;
    }
}

size_t VoicePool::allocate_voice_slot(uint8_t channel, uint8_t note) const {
    for (size_t i = 0; i < kMaxVoices; ++i) {
        if (voices_[i].active && voices_[i].channel == channel && voices_[i].note == note) {
            return i;
        }
    }
    for (size_t i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            return i;
        }
    }

    int oldest_released = -1;
    uint64_t oldest_us = UINT64_MAX;
    for (size_t i = 0; i < kMaxVoices; ++i) {
        if (voices_[i].released && voices_[i].start_us < oldest_us) {
            oldest_us = voices_[i].start_us;
            oldest_released = static_cast<int>(i);
        }
    }
    if (oldest_released >= 0) {
        return static_cast<size_t>(oldest_released);
    }

    size_t lowest_slot = 0;
    uint8_t lowest_prio = get_synth_patch(voices_[0].patch).priority;
    for (size_t i = 1; i < kMaxVoices; ++i) {
        const uint8_t prio = get_synth_patch(voices_[i].patch).priority;
        if (prio < lowest_prio) {
            lowest_prio = prio;
            lowest_slot = i;
        }
    }
    return lowest_slot;
}

void VoicePool::trigger_note(uint8_t channel, uint8_t note, uint8_t velocity, uint64_t event_us) {
    const bool is_drum = (channel == 9);
    const PatchId patch_id = is_drum ? patch_from_gm_drum(note) : channels_[channel].patch;
    const SynthPatch& patch = get_synth_patch(patch_id);
    const size_t slot = allocate_voice_slot(channel, note);

    ActiveVoice& v = voices_[slot];
    v.active = true;
    v.is_drum = is_drum;
    v.released = false;
    v.channel = channel;
    v.note = note;
    v.velocity = velocity;
    v.patch = patch_id;
    v.base_freq_hz = is_drum
                         ? patch.sweep_start_hz
                         : midi_note_to_freq_hz(note, channels_[channel].pitch_bend_cents, true);
    v.start_us = event_us;
    v.release_us = 0;
}

void VoicePool::release_note(uint8_t channel, uint8_t note, uint64_t event_us) {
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

void VoicePool::release_channel(uint8_t channel, uint64_t event_us) {
    for (auto& v : voices_) {
        if (v.active && !v.released && v.channel == channel) {
            v.released = true;
            v.release_us = event_us;
        }
    }
}

void VoicePool::update_channel_pitch(uint8_t channel) {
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

void VoicePool::expire_finished(uint64_t now_us) {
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
}

bool VoicePool::any_active() const {
    for (const auto& v : voices_) {
        if (v.active) {
            return true;
        }
    }
    return false;
}

int VoicePool::pick_drum_voice() const {
    int best_drum = -1;
    uint8_t best_prio = 0;
    for (size_t i = 0; i < kMaxVoices; ++i) {
        const ActiveVoice& v = voices_[i];
        if (!v.active || !v.is_drum) {
            continue;
        }
        const uint8_t prio = get_synth_patch(v.patch).priority;
        if (best_drum < 0 || prio > best_prio ||
            (prio == best_prio && v.start_us > voices_[static_cast<size_t>(best_drum)].start_us)) {
            best_drum = static_cast<int>(i);
            best_prio = prio;
        }
    }
    return best_drum;
}

int VoicePool::pick_melodic_voice(uint64_t now_us) const {
    std::array<int, kMaxVoices> lead_indices{};
    size_t lead_count = 0;
    int best_bass = -1;

    for (size_t i = 0; i < kMaxVoices; ++i) {
        const ActiveVoice& v = voices_[i];
        if (!v.active || v.is_drum || v.released) {
            continue;
        }
        if (get_synth_patch(v.patch).is_bass) {
            if (best_bass < 0 || v.start_us > voices_[static_cast<size_t>(best_bass)].start_us) {
                best_bass = static_cast<int>(i);
            }
        } else {
            lead_indices[lead_count++] = static_cast<int>(i);
        }
    }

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
        const uint64_t anchor = voices_[static_cast<size_t>(lead_indices[0])].start_us;
        const uint64_t elapsed_ms = (now_us >= anchor) ? ((now_us - anchor) / 1000ULL) : 0ULL;
        return lead_indices[static_cast<size_t>((elapsed_ms / 32ULL) % lead_count)];
    }

    return best_bass;
}

int VoicePool::pick_release_tail() const {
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

int VoicePool::select_voice(uint64_t now_us) const {
    const int drum = pick_drum_voice();
    if (drum >= 0) {
        return drum;
    }
    const int melodic = pick_melodic_voice(now_us);
    if (melodic >= 0) {
        return melodic;
    }
    return pick_release_tail();
}

MidiSynthOutput VoicePool::synthesize(uint64_t now_us, uint32_t& rng_state) const {
    MidiSynthOutput out{};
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
        patch, v.base_freq_hz, elapsed_us, channels_[v.channel].modulation, rng_state);
    const uint8_t duty = evaluate_patch_duty(patch, freq_hz, elapsed_us);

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
