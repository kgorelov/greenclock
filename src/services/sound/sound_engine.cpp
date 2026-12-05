#include "services/sound/sound_engine.hpp"

#include <algorithm>

#include "domain/math_utils.hpp"
#include "services/sound/modulation.hpp"

namespace services {

namespace {

bool has_positive_duration(const SoundPattern& pattern) {
    if (pattern.segments == nullptr || pattern.segment_count == 0) {
        return false;
    }
    for (uint16_t i = 0; i < pattern.segment_count; ++i) {
        if (pattern.segments[i].duration_ms > 0) {
            return true;
        }
    }
    return false;
}

uint16_t compute_segment_envelope_q8(const SoundSegment& seg,
                                     uint64_t elapsed_us,
                                     uint64_t duration_us) {
    // Bell-like gentle decay from peak (256) to sustain (~200/256 ~= 78%) on longer notes (>= 140 ms).
    const uint64_t attack_us = static_cast<uint64_t>(seg.attack_ms) * 1000ULL;
    const uint64_t release_us = static_cast<uint64_t>(seg.release_ms) * 1000ULL;
    uint16_t decay_ms = 0;
    uint8_t sustain_pct = 100;
    if (duration_us >= 140'000ULL && (attack_us + release_us) < duration_us) {
        decay_ms = static_cast<uint16_t>((duration_us - attack_us - release_us) / 1000ULL);
        sustain_pct = 78;
    }

    const bool in_release = (release_us > 0 && duration_us > elapsed_us && (duration_us - elapsed_us) < release_us);
    const uint64_t release_elapsed_us = in_release ? (release_us - (duration_us - elapsed_us)) : 0ULL;
    return sound_mod::adsr_envelope_q8(
        elapsed_us, seg.attack_ms, decay_ms, sustain_pct, in_release, release_elapsed_us, seg.release_ms);
}

uint32_t apply_expressive_pitch(uint32_t base_freq_hz,
                                const SoundPattern& pattern,
                                const SoundSegment& seg,
                                uint64_t elapsed_us) {
    if (base_freq_hz == 0 || seg.frequency_end_hz != seg.frequency_start_hz) {
        return base_freq_hz;
    }

    int32_t permille_offset = 0;
    if (pattern.enable_harmonics && seg.duration_ms >= 90) {
        permille_offset += sound_mod::onset_pitch_scoop_permille(elapsed_us, 14, -14);
    }
    if (pattern.enable_vibrato && seg.duration_ms >= 180 && elapsed_us >= 45'000ULL) {
        permille_offset += sound_mod::triangle_lfo_bipolar(elapsed_us - 45'000ULL, 160, 6);
    }
    return sound_mod::apply_pitch_mod_hz(base_freq_hz, permille_offset);
}

}  // namespace

SoundEngine::SoundEngine(drivers::IPiezoDriver& driver) : driver_(driver) {}

bool SoundEngine::request(const SoundPattern& pattern,
                          bool loop,
                          uint8_t volume_percent,
                          uint64_t now_us) {
    const bool is_midi = (pattern.midi_data != nullptr && pattern.midi_size > 0);
    if (pattern.priority == SoundPriority::None || (!is_midi && !has_positive_duration(pattern))) {
        if (!active_) {
            driver_.silence();
        }
        return false;
    }

    if (active_) {
        const uint8_t incoming_prio = static_cast<uint8_t>(pattern.priority);
        const uint8_t active_prio = static_cast<uint8_t>(current_pattern_.priority);
        if (incoming_prio < active_prio) {
            return false;
        }
        if (incoming_prio == active_prio && !pattern.allow_same_priority_replace) {
            return false;
        }
    }

    if (is_midi) {
        if (!midi_player_.load(pattern.midi_data, pattern.midi_size, now_us)) {
            if (!active_) {
                driver_.silence();
            }
            return false;
        }
    } else {
        midi_player_.reset();
    }

    current_pattern_ = pattern;
    loop_ = loop;
    volume_percent_ = std::min<uint8_t>(volume_percent, 100);
    segment_index_ = 0;
    segment_start_us_ = now_us;
    active_ = true;

    process(now_us);
    return true;
}

void SoundEngine::process(uint64_t now_us) {
    if (!active_) {
        return;
    }
    if (current_pattern_.midi_data != nullptr && current_pattern_.midi_size > 0) {
        process_midi(now_us);
        return;
    }
    process_segments(now_us);
}

void SoundEngine::process_midi(uint64_t now_us) {
    const MidiSynthOutput synth = midi_player_.process(now_us, loop_);
    if (synth.finished) {
        stop();
        return;
    }
    if (!synth.active || volume_percent_ == 0 || synth.freq_hz == 0) {
        driver_.silence();
        return;
    }
    const uint8_t eff_vol = static_cast<uint8_t>(std::max<uint32_t>(
        1u, (static_cast<uint32_t>(volume_percent_) * synth.voice_volume_pct + 50u) / 100u));
    const uint8_t duty = compute_drive_duty(
        synth.freq_hz, synth.nominal_duty, eff_vol, synth.env_q8, synth.voice_elapsed_us);
    if (duty == 0) {
        driver_.silence();
    } else {
        driver_.set_tone(synth.freq_hz, duty);
    }
}

bool SoundEngine::advance_segment_cursor(uint64_t now_us) {
    uint8_t transitions = 0;
    while (transitions < kMaxSegmentTransitionsPerUpdate) {
        const SoundSegment& seg = current_pattern_.segments[segment_index_];
        const uint64_t duration_us = static_cast<uint64_t>(seg.duration_ms) * 1000ULL;
        const uint64_t elapsed_us = (now_us >= segment_start_us_) ? (now_us - segment_start_us_) : 0ULL;

        if (elapsed_us < duration_us) {
            break;
        }

        segment_start_us_ += duration_us;
        ++segment_index_;
        ++transitions;

        if (segment_index_ >= current_pattern_.segment_count) {
            if (!loop_) {
                stop();
                return false;
            }
            segment_index_ = 0;
        }
    }

    if (transitions >= kMaxSegmentTransitionsPerUpdate && now_us > segment_start_us_) {
        segment_start_us_ = now_us;
    }
    return true;
}

void SoundEngine::process_segments(uint64_t now_us) {
    if (current_pattern_.segments == nullptr || current_pattern_.segment_count == 0) {
        stop();
        return;
    }
    if (!advance_segment_cursor(now_us)) {
        return;
    }

    const SoundSegment& seg = current_pattern_.segments[segment_index_];
    if (seg.type == SegmentType::Silence || seg.duty_percent == 0 || volume_percent_ == 0) {
        driver_.silence();
        return;
    }

    const uint64_t duration_us = static_cast<uint64_t>(seg.duration_ms) * 1000ULL;
    const uint64_t elapsed_us = (now_us >= segment_start_us_) ? (now_us - segment_start_us_) : 0ULL;

    const uint32_t freq_hz = (seg.frequency_end_hz != seg.frequency_start_hz && duration_us > 0)
                                 ? static_cast<uint32_t>(domain::linear_ramp(
                                       seg.frequency_start_hz, seg.frequency_end_hz, elapsed_us, duration_us))
                                 : apply_expressive_pitch(seg.frequency_start_hz, current_pattern_, seg, elapsed_us);

    const uint16_t env_q8 = compute_segment_envelope_q8(seg, elapsed_us, duration_us);
    uint8_t nominal_duty = seg.duty_percent;

    if (current_pattern_.enable_harmonics && seg.duration_ms >= 120 && nominal_duty > 24 && nominal_duty < 100) {
        const int32_t mod = sound_mod::triangle_shimmer(elapsed_us, 60, 6);
        nominal_duty = static_cast<uint8_t>(std::clamp<int32_t>(static_cast<int32_t>(nominal_duty) + mod, 18, 98));
    }

    const uint8_t duty = compute_drive_duty(freq_hz, nominal_duty, volume_percent_, env_q8, elapsed_us);
    if (duty == 0) {
        driver_.silence();
    } else {
        driver_.set_tone(freq_hz, duty);
    }
}

void SoundEngine::stop() {
    driver_.silence();
    midi_player_.reset();
    active_ = false;
    loop_ = false;
    segment_index_ = 0;
    segment_start_us_ = 0;
    current_pattern_ = SoundPattern{};
}

uint8_t SoundEngine::compute_drive_duty(uint32_t freq_hz,
                                        uint8_t nominal_duty_percent,
                                        uint8_t volume_percent,
                                        uint16_t env_q8,
                                        uint64_t elapsed_us) const {
    if (nominal_duty_percent == 0 || volume_percent == 0) {
        return 0;
    }

    const uint32_t floor_for_freq = min_audible_duty_for_freq(freq_hz);
    const uint32_t max_duty = std::min<uint32_t>(nominal_duty_percent, kMaxAudibleDutyPct);
    const uint32_t min_duty = std::min<uint32_t>(floor_for_freq, max_duty);
    const uint32_t clamped_vol = std::min<uint32_t>(volume_percent, 100u);

    uint32_t target_duty = max_duty;
    if (clamped_vol <= 10u) {
        target_duty = std::max<uint32_t>(1u, (min_duty * clamped_vol + 5u) / 10u);
    } else if (clamped_vol < 100u) {
        const uint32_t num = clamped_vol - 10u;
        const uint32_t span = max_duty - min_duty;
        const uint32_t lin_q16 = (num * 65536u) / 90u;
        const uint32_t quad_q16 = (num * num * 65536u) / 8100u;
        const uint32_t curve_q16 = (lin_q16 + 3u * quad_q16) / 4u;
        target_duty = min_duty + (span * curve_q16 + 32768u) / 65536u;
    }

    switch (envelope_mode_) {
        case EnvelopeMode::None:
            return static_cast<uint8_t>(target_duty);
        case EnvelopeMode::DutyRamp: {
            const uint32_t ramp_floor = std::min<uint32_t>(floor_for_freq, target_duty);
            const uint32_t scaled =
                ramp_floor + ((target_duty - ramp_floor) * static_cast<uint32_t>(env_q8) + 128u) / 256u;
            return static_cast<uint8_t>(std::max<uint32_t>(1u, scaled));
        }
        case EnvelopeMode::BurstGate: {
            if (env_q8 < 256u) {
                const uint32_t gate_phase_ms = static_cast<uint32_t>((elapsed_us / 1000ULL) % 4ULL);
                const uint32_t threshold = (static_cast<uint32_t>(env_q8) * 4u + 128u) / 256u;
                if (gate_phase_ms >= threshold) {
                    return 0;
                }
            }
            return static_cast<uint8_t>(target_duty);
        }
    }
    return static_cast<uint8_t>(target_duty);
}

}  // namespace services
