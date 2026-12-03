#include "services/sound/sound_engine.hpp"

#include <algorithm>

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

uint16_t compute_envelope_q8(const SoundSegment& seg,
                             uint64_t elapsed_us,
                             uint64_t duration_us) {
    uint16_t env_q8 = 256;
    const uint64_t attack_us = static_cast<uint64_t>(seg.attack_ms) * 1000ULL;
    const uint64_t release_us = static_cast<uint64_t>(seg.release_ms) * 1000ULL;

    if (attack_us > 0 && elapsed_us < attack_us) {
        env_q8 = static_cast<uint16_t>((elapsed_us * 256ULL) / attack_us);
    } else if (duration_us >= 140'000ULL && (attack_us + release_us) < duration_us) {
        // Gentle bell-like decay from peak (256) toward sustain (~200/256) on longer notes.
        const uint64_t body_us = duration_us - attack_us - release_us;
        const uint64_t body_elapsed_us = elapsed_us - attack_us;
        if (body_elapsed_us < body_us && body_us > 0) {
            const uint16_t drop = static_cast<uint16_t>((body_elapsed_us * 56ULL) / body_us);
            env_q8 = static_cast<uint16_t>(256u - drop);
        } else if (body_elapsed_us >= body_us) {
            env_q8 = 200u;
        }
    }

    if (release_us > 0 && duration_us > elapsed_us) {
        const uint64_t remaining_us = duration_us - elapsed_us;
        if (remaining_us < release_us) {
            const uint16_t release_q8 = static_cast<uint16_t>((remaining_us * 256ULL) / release_us);
            env_q8 = std::min(env_q8, release_q8);
        }
    }
    return env_q8;
}

uint32_t apply_expressive_pitch(uint32_t base_freq_hz,
                                const SoundPattern& pattern,
                                const SoundSegment& seg,
                                uint64_t elapsed_us) {
    if (base_freq_hz == 0 || seg.frequency_end_hz != seg.frequency_start_hz) {
        return base_freq_hz;
    }

    int32_t permille_offset = 0;

    // Warm onset pitch scoop (-1.4% -> 0% over first 14 ms) softens square-wave attack harshness.
    if (pattern.enable_harmonics && seg.duration_ms >= 90 && elapsed_us < 14'000ULL) {
        const int32_t remaining = static_cast<int32_t>(14'000ULL - elapsed_us);
        permille_offset -= (14 * remaining) / 14'000;
    }

    // Subtle ~6.25 Hz triangle vibrato (+/- 0.6%) on sustained notes (>= 180 ms) after 45 ms onset.
    if (pattern.enable_vibrato && seg.duration_ms >= 180 && elapsed_us >= 45'000ULL) {
        const uint32_t phase_ms = static_cast<uint32_t>(((elapsed_us - 45'000ULL) / 1000ULL) % 160ULL);
        // Triangle wave in [-40 .. +40] mapped to [-6 .. +6] permille (+/- 0.6%)
        int32_t tri = 0;
        if (phase_ms < 40u) {
            tri = static_cast<int32_t>(phase_ms);
        } else if (phase_ms < 120u) {
            tri = 80 - static_cast<int32_t>(phase_ms);
        } else {
            tri = static_cast<int32_t>(phase_ms) - 160;
        }
        permille_offset += (tri * 6) / 40;
    }

    if (permille_offset == 0) {
        return base_freq_hz;
    }

    const int32_t delta_hz = (static_cast<int32_t>(base_freq_hz) * permille_offset) / 1000;
    const int32_t adjusted = static_cast<int32_t>(base_freq_hz) + delta_hz;
    return (adjusted >= 200) ? static_cast<uint32_t>(adjusted) : 200u;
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
        return;
    }
    if (current_pattern_.segments == nullptr || current_pattern_.segment_count == 0) {
        stop();
        return;
    }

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
                return;
            }
            segment_index_ = 0;
        }
    }

    if (transitions >= kMaxSegmentTransitionsPerUpdate && now_us > segment_start_us_) {
        // Bound catch-up work after long stalls (e.g. flash erase) so we don't fast-forward
        // through many loops on subsequent 1 ms ticks.
        segment_start_us_ = now_us;
    }

    const SoundSegment& seg = current_pattern_.segments[segment_index_];
    if (seg.type == SegmentType::Silence || seg.duty_percent == 0 || volume_percent_ == 0) {
        driver_.silence();
        return;
    }

    const uint64_t duration_us = static_cast<uint64_t>(seg.duration_ms) * 1000ULL;
    const uint64_t elapsed_us = (now_us >= segment_start_us_) ? (now_us - segment_start_us_) : 0ULL;

    uint32_t freq_hz = seg.frequency_start_hz;
    if (seg.frequency_end_hz != seg.frequency_start_hz && duration_us > 0) {
        const int32_t df = static_cast<int32_t>(seg.frequency_end_hz) -
                           static_cast<int32_t>(seg.frequency_start_hz);
        const int32_t delta = static_cast<int32_t>(
            (static_cast<int64_t>(df) * static_cast<int64_t>(elapsed_us)) /
            static_cast<int64_t>(duration_us));
        freq_hz = static_cast<uint32_t>(static_cast<int32_t>(seg.frequency_start_hz) + delta);
    } else {
        freq_hz = apply_expressive_pitch(freq_hz, current_pattern_, seg, elapsed_us);
    }

    const uint16_t env_q8 = compute_envelope_q8(seg, elapsed_us, duration_us);
    uint8_t nominal_duty = seg.duty_percent;

    // Harmonic PWM shimmer (~16.6 Hz duty modulation) adds even/odd harmonic movement
    // on sustained notes when enabled, avoiding static square-wave harshness.
    if (current_pattern_.enable_harmonics && seg.duration_ms >= 120 && nominal_duty > 24 && nominal_duty < 100) {
        const uint32_t phase_ms = static_cast<uint32_t>((elapsed_us / 1000ULL) % 60ULL);
        const int32_t mod = (phase_ms < 30u)
                                ? (static_cast<int32_t>(phase_ms) * 12 / 30 - 6)
                                : (6 - static_cast<int32_t>(phase_ms - 30u) * 12 / 30);
        const int32_t shifted = static_cast<int32_t>(nominal_duty) + mod;
        nominal_duty = static_cast<uint8_t>(std::clamp<int32_t>(shifted, 18, 98));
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

    // Convex (quadratic) mapping across [min_duty .. max_duty] keeps low volumes
    // near the ~195 us pulse-width knee so V 10..V 100 scale smoothly at all pitches.
    uint32_t target_duty = max_duty;
    if (clamped_vol <= 10u) {
        target_duty = std::max<uint32_t>(1u, (min_duty * clamped_vol + 5u) / 10u);
    } else if (clamped_vol < 100u) {
        const uint32_t num = clamped_vol - 10u;
        const uint32_t span = max_duty - min_duty;
        // Blend 25% linear + 75% quadratic (in Q16) so every 10% step stays distinct and monotonic.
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
