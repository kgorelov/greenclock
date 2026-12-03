#include "services/sound/synth_patch.hpp"

#include <algorithm>
#include <array>

namespace services {

namespace {

constexpr std::array<uint16_t, 12> kOctave8Hz = {
    4186, 4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902,
};

constexpr SynthPatch kPatches[] = {
    // LeadSquare: warm expressive chiptune square lead
    {
        "lead_square",
        SynthOscMode::Pulse,
        3,
        0,
        0,
        0,
        -12,
        12,
        5,
        55,
        160,
        {42, 64, 140, 5, 60},
        {10, 140, 78, 35, 0},
        true,
        false,
    },
    // LeadPulse: punchy narrow-pulse synth lead
    {
        "lead_pulse",
        SynthOscMode::Pulse,
        3,
        0,
        0,
        0,
        -10,
        10,
        4,
        65,
        150,
        {30, 56, 110, 6, 56},
        {6, 120, 72, 28, 0},
        true,
        false,
    },
    // SynthBass: tight, zero-vibrato, high-duty low-end punch
    {
        "synth_bass",
        SynthOscMode::Pulse,
        2,
        0,
        0,
        0,
        -8,
        8,
        0,
        0,
        160,
        {72, 64, 90, 0, 60},
        {6, 110, 74, 24, 0},
        true,
        true,
    },
    // Pluck: snappy decay for arpeggios, bells, and staccato backing
    {
        "pluck",
        SynthOscMode::Pulse,
        2,
        0,
        0,
        0,
        -6,
        8,
        3,
        90,
        160,
        {48, 36, 120, 4, 60},
        {4, 130, 44, 30, 0},
        true,
        false,
    },
    // Pad: softer attack, sustained vibrato
    {
        "pad",
        SynthOscMode::Pulse,
        1,
        0,
        0,
        0,
        0,
        0,
        6,
        75,
        170,
        {46, 68, 220, 5, 70},
        {24, 180, 84, 50, 0},
        true,
        false,
    },
    // DrumKick: fast downward pitch sweep punch
    {
        "drum_kick",
        SynthOscMode::SweepDown,
        5,
        540,
        200,
        28,
        0,
        0,
        0,
        0,
        160,
        {96, 86, 28, 0, 60},
        {2, 24, 25, 10, 34},
        false,
        true,
    },
    // DrumSnare: crisp LFSR noise burst in upper-mid band
    {
        "drum_snare",
        SynthOscMode::Noise,
        5,
        1350,
        3600,
        2,
        0,
        0,
        0,
        0,
        160,
        {90, 70, 26, 0, 60},
        {1, 22, 20, 8, 28},
        false,
        false,
    },
    // DrumHiHatClosed: brief high-frequency metallic tick
    {
        "drum_hat_c",
        SynthOscMode::Noise,
        4,
        3400,
        6200,
        2,
        0,
        0,
        0,
        0,
        160,
        {60, 52, 14, 0, 60},
        {1, 12, 15, 4, 15},
        false,
        false,
    },
    // DrumHiHatOpen: slightly longer shimmering noise burst
    {
        "drum_hat_o",
        SynthOscMode::Noise,
        4,
        2800,
        5400,
        2,
        0,
        0,
        0,
        0,
        160,
        {68, 54, 34, 0, 60},
        {1, 30, 20, 10, 36},
        false,
        false,
    },
    // DrumTom: tuned downward tom sweep
    {
        "drum_tom",
        SynthOscMode::SweepDown,
        5,
        880,
        320,
        26,
        0,
        0,
        0,
        0,
        160,
        {88, 72, 26, 0, 60},
        {2, 22, 25, 8, 30},
        false,
        false,
    },
};

uint8_t compensated_note_duty(uint16_t freq_hz) {
    if (freq_hz >= 1850) {
        return 92;
    }
    if (freq_hz >= 1500) {
        return 85;
    }
    if (freq_hz >= 1150) {
        return 78;
    }
    if (freq_hz >= 850) {
        return 72;
    }
    return 66;
}

uint32_t next_xorshift32(uint32_t& state) {
    if (state == 0) {
        state = 0xA5A55A5Au;
    }
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
}

}  // namespace

const SynthPatch& get_synth_patch(PatchId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx < (sizeof(kPatches) / sizeof(kPatches[0]))) {
        return kPatches[idx];
    }
    return kPatches[0];
}

PatchId patch_from_gm_program(uint8_t program, uint8_t channel) {
    if (channel == 9) {
        return PatchId::DrumKick;
    }
    if (program >= 32 && program <= 39) {
        return PatchId::SynthBass;
    }
    if (program == 87) {
        return PatchId::SynthBass;
    }
    if (program == 80) {
        return PatchId::LeadSquare;
    }
    if (program >= 81 && program <= 86) {
        return PatchId::LeadPulse;
    }
    if ((program >= 48 && program <= 55) || (program >= 88 && program <= 95)) {
        return PatchId::Pad;
    }
    if (program <= 31 || (program >= 40 && program <= 47) || (program >= 104 && program <= 111)) {
        return PatchId::Pluck;
    }
    return PatchId::LeadSquare;
}

PatchId patch_from_gm_drum(uint8_t midi_note) {
    switch (midi_note) {
        case 35:
        case 36:
            return PatchId::DrumKick;
        case 37:
        case 38:
        case 39:
        case 40:
            return PatchId::DrumSnare;
        case 41:
        case 43:
        case 45:
        case 47:
        case 48:
        case 50:
            return PatchId::DrumTom;
        case 46:
        case 49:
        case 51:
        case 52:
        case 55:
        case 57:
        case 59:
            return PatchId::DrumHiHatOpen;
        default:
            return PatchId::DrumHiHatClosed;
    }
}

uint16_t midi_note_to_freq_hz(uint8_t midi_note, int16_t bend_cents, bool fold_to_piezo_range) {
    if (midi_note > 127) {
        midi_note = 127;
    }
    const int note_in_oct = static_cast<int>(midi_note) % 12;
    const int octave = static_cast<int>(midi_note) / 12 - 1;  // MIDI 69 (A4) -> octave 4
    const uint32_t oct8_hz = kOctave8Hz[static_cast<size_t>(note_in_oct)];

    uint32_t freq_hz = oct8_hz;
    if (octave < 8) {
        const int shift = 8 - octave;
        freq_hz = (oct8_hz + (1u << (shift - 1))) >> shift;
    } else if (octave > 8) {
        freq_hz = oct8_hz << (octave - 8);
    }

    if (bend_cents != 0) {
        // 1 cent ~= 0.5777 permille (1/1200 octave). Linear over +/- 200 cents is accurate within <1%.
        const int32_t permille = (static_cast<int32_t>(bend_cents) * 578) / 1000;
        const int32_t adjusted = static_cast<int32_t>(freq_hz) +
                                 (static_cast<int32_t>(freq_hz) * permille) / 1000;
        freq_hz = static_cast<uint32_t>(std::max<int32_t>(adjusted, 20));
    }

    if (fold_to_piezo_range) {
        while (freq_hz < 247u) {
            freq_hz <<= 1;
        }
    }
    if (freq_hz < 200u) {
        freq_hz = 200u;
    } else if (freq_hz > 20000u) {
        freq_hz = 20000u;
    }
    return static_cast<uint16_t>(freq_hz);
}

uint16_t evaluate_patch_envelope_q8(const SynthPatch& patch,
                                    uint64_t elapsed_us,
                                    bool released,
                                    uint64_t release_elapsed_us) {
    const uint64_t attack_us = static_cast<uint64_t>(patch.env.attack_ms) * 1000ULL;
    const uint64_t decay_us = static_cast<uint64_t>(patch.env.decay_ms) * 1000ULL;
    const uint64_t release_us = static_cast<uint64_t>(patch.env.release_ms) * 1000ULL;
    const uint16_t sustain_q8 =
        static_cast<uint16_t>((static_cast<uint32_t>(patch.env.sustain_pct) * 256u + 50u) / 100u);

    uint16_t env_q8 = sustain_q8;
    if (attack_us > 0 && elapsed_us < attack_us) {
        env_q8 = static_cast<uint16_t>((elapsed_us * 256ULL) / attack_us);
    } else if (decay_us > 0 && (elapsed_us - attack_us) < decay_us) {
        const uint64_t dec_elapsed = elapsed_us - attack_us;
        const uint16_t drop = static_cast<uint16_t>(
            (static_cast<uint64_t>(256u - sustain_q8) * dec_elapsed) / decay_us);
        env_q8 = static_cast<uint16_t>(256u - drop);
    } else if (decay_us == 0 && attack_us == 0) {
        env_q8 = 256u;
    }

    if (released) {
        if (release_us == 0 || release_elapsed_us >= release_us) {
            return 0u;
        }
        const uint64_t remaining = release_us - release_elapsed_us;
        const uint16_t rel_scale = static_cast<uint16_t>((remaining * 256ULL) / release_us);
        env_q8 = static_cast<uint16_t>((static_cast<uint32_t>(env_q8) * rel_scale) / 256u);
    }

    return std::min<uint16_t>(env_q8, 256u);
}

uint32_t evaluate_patch_freq_hz(const SynthPatch& patch,
                                uint32_t base_freq_hz,
                                uint64_t elapsed_us,
                                uint8_t mod_wheel,
                                uint32_t& rng_state) {
    if (patch.osc_mode == SynthOscMode::SweepDown) {
        const uint64_t sweep_us = static_cast<uint64_t>(patch.sweep_ms) * 1000ULL;
        if (sweep_us == 0 || elapsed_us >= sweep_us) {
            return patch.sweep_end_hz;
        }
        const int32_t df = static_cast<int32_t>(patch.sweep_end_hz) -
                           static_cast<int32_t>(patch.sweep_start_hz);
        const int32_t delta = static_cast<int32_t>(
            (static_cast<int64_t>(df) * static_cast<int64_t>(elapsed_us)) /
            static_cast<int64_t>(sweep_us));
        return static_cast<uint32_t>(static_cast<int32_t>(patch.sweep_start_hz) + delta);
    }

    if (patch.osc_mode == SynthOscMode::Noise) {
        const uint32_t min_hz = patch.sweep_start_hz;
        const uint32_t max_hz = std::max<uint32_t>(patch.sweep_end_hz, min_hz + 1u);
        const uint32_t span = max_hz - min_hz;
        const uint32_t rnd = next_xorshift32(rng_state);
        return min_hz + (rnd % span);
    }

    if (base_freq_hz == 0) {
        return 0;
    }

    int32_t permille_offset = 0;

    if (patch.onset_scoop_permille != 0 && patch.onset_scoop_ms > 0) {
        const uint64_t scoop_us = static_cast<uint64_t>(patch.onset_scoop_ms) * 1000ULL;
        if (elapsed_us < scoop_us) {
            const int32_t remaining = static_cast<int32_t>(scoop_us - elapsed_us);
            permille_offset += (static_cast<int32_t>(patch.onset_scoop_permille) * remaining) /
                               static_cast<int32_t>(scoop_us);
        }
    }

    const uint32_t vib_depth = static_cast<uint32_t>(patch.vibrato_depth_permille) +
                               (static_cast<uint32_t>(mod_wheel) * 6u) / 127u;
    const uint64_t vib_delay_us = static_cast<uint64_t>(patch.vibrato_delay_ms) * 1000ULL;
    if (vib_depth > 0 && patch.vibrato_period_ms >= 40 && elapsed_us >= vib_delay_us) {
        const uint32_t period = patch.vibrato_period_ms;
        const uint32_t q = period / 4u;
        const uint32_t phase_ms =
            static_cast<uint32_t>(((elapsed_us - vib_delay_us) / 1000ULL) % period);
        int32_t tri = 0;
        if (phase_ms < q) {
            tri = static_cast<int32_t>(phase_ms);
        } else if (phase_ms < 3u * q) {
            tri = static_cast<int32_t>(2u * q) - static_cast<int32_t>(phase_ms);
        } else {
            tri = static_cast<int32_t>(phase_ms) - static_cast<int32_t>(period);
        }
        permille_offset += (tri * static_cast<int32_t>(vib_depth)) / static_cast<int32_t>(q);
    }

    if (permille_offset == 0) {
        return base_freq_hz;
    }

    const int32_t delta_hz = (static_cast<int32_t>(base_freq_hz) * permille_offset) / 1000;
    const int32_t adjusted = static_cast<int32_t>(base_freq_hz) + delta_hz;
    return (adjusted >= 200) ? static_cast<uint32_t>(adjusted) : 200u;
}

uint8_t evaluate_patch_duty(const SynthPatch& patch, uint32_t freq_hz, uint64_t elapsed_us) {
    int32_t base_duty = patch.filter.duty_sustain_pct;
    const uint64_t sweep_us = static_cast<uint64_t>(patch.filter.sweep_ms) * 1000ULL;
    if (sweep_us > 0 && elapsed_us < sweep_us) {
        const int32_t d_start = patch.filter.duty_start_pct;
        const int32_t d_sust = patch.filter.duty_sustain_pct;
        base_duty = d_start + static_cast<int32_t>(
                                  (static_cast<int64_t>(d_sust - d_start) *
                                   static_cast<int64_t>(elapsed_us)) /
                                  static_cast<int64_t>(sweep_us));
    }

    if (patch.freq_compensate_duty) {
        const int32_t comp = compensated_note_duty(static_cast<uint16_t>(std::min<uint32_t>(freq_hz, 4000u)));
        base_duty = (base_duty + comp) / 2;
    }

    if (patch.filter.shimmer_depth > 0 && patch.filter.shimmer_period_ms >= 10) {
        const uint32_t period = patch.filter.shimmer_period_ms;
        const uint32_t half = period / 2u;
        const uint32_t depth = patch.filter.shimmer_depth;
        const uint32_t phase_ms = static_cast<uint32_t>((elapsed_us / 1000ULL) % period);
        const int32_t mod = (phase_ms < half)
                                ? (static_cast<int32_t>(phase_ms * (depth * 2u) / half) -
                                   static_cast<int32_t>(depth))
                                : (static_cast<int32_t>(depth) -
                                   static_cast<int32_t>((phase_ms - half) * (depth * 2u) / half));
        base_duty += mod;
    }

    return static_cast<uint8_t>(std::clamp<int32_t>(base_duty, 18, 98));
}

}  // namespace services
