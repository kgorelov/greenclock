#include "services/sound/synth_patch.hpp"

#include <algorithm>
#include <array>

#include "domain/math_utils.hpp"
#include "domain/string_utils.hpp"
#include "services/sound/modulation.hpp"

namespace services {

namespace {

constexpr std::array<uint16_t, 12> kOctave8Hz = {
    4186, 4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902,
};

struct PulseSpec {
    const char* name;
    uint8_t priority;
    int8_t onset_scoop_permille;
    uint16_t onset_scoop_ms;
    uint8_t vibrato_depth_permille;
    uint16_t vibrato_delay_ms;
    uint16_t vibrato_period_ms;
    SynthFilter filter;
    SynthEnvelope env;
    bool is_bass = false;
};

constexpr SynthPatch make_pulse_patch(PulseSpec s) {
    return SynthPatch{
        s.name,
        SynthOscMode::Pulse,
        s.priority,
        0,
        0,
        0,
        s.onset_scoop_permille,
        s.onset_scoop_ms,
        s.vibrato_depth_permille,
        s.vibrato_delay_ms,
        s.vibrato_period_ms,
        s.filter,
        s.env,
        true,
        s.is_bass,
    };
}

constexpr SynthPatch make_sweep_drum(const char* name,
                                     uint16_t start_hz,
                                     uint16_t end_hz,
                                     uint16_t sweep_ms,
                                     SynthFilter filter,
                                     SynthEnvelope env,
                                     bool is_bass) {
    return SynthPatch{
        name,
        SynthOscMode::SweepDown,
        5,
        start_hz,
        end_hz,
        sweep_ms,
        0,
        0,
        0,
        0,
        160,
        filter,
        env,
        false,
        is_bass,
    };
}

constexpr SynthPatch make_noise_drum(const char* name,
                                     uint8_t priority,
                                     uint16_t min_hz,
                                     uint16_t max_hz,
                                     SynthFilter filter,
                                     SynthEnvelope env) {
    return SynthPatch{
        name,
        SynthOscMode::Noise,
        priority,
        min_hz,
        max_hz,
        2,
        0,
        0,
        0,
        0,
        160,
        filter,
        env,
        false,
        false,
    };
}

constexpr std::array<SynthPatch, kPatchCount> kDefaultPatches = {
    make_pulse_patch({"lead_square", 3, -12, 12, 5, 55, 160, {42, 64, 140, 5, 60}, {10, 140, 78, 35, 0}, false}),
    make_pulse_patch({"lead_pulse", 3, -10, 10, 4, 65, 150, {30, 56, 110, 6, 56}, {6, 120, 72, 28, 0}, false}),
    make_pulse_patch({"synth_bass", 2, -8, 8, 0, 0, 160, {72, 64, 90, 0, 60}, {6, 110, 74, 24, 0}, true}),
    make_pulse_patch({"pluck", 2, -6, 8, 3, 90, 160, {48, 36, 120, 4, 60}, {4, 130, 44, 30, 0}, false}),
    make_pulse_patch({"pad", 1, 0, 0, 6, 75, 170, {46, 68, 220, 5, 70}, {24, 180, 84, 50, 0}, false}),
    make_sweep_drum("drum_kick", 540, 200, 28, {96, 86, 28, 0, 60}, {2, 24, 25, 10, 34}, true),
    make_noise_drum("drum_snare", 5, 1350, 3600, {90, 70, 26, 0, 60}, {1, 22, 20, 8, 28}),
    make_noise_drum("drum_hat_c", 4, 3400, 6200, {60, 52, 14, 0, 60}, {1, 12, 15, 4, 15}),
    make_noise_drum("drum_hat_o", 4, 2800, 5400, {68, 54, 34, 0, 60}, {1, 30, 20, 10, 36}),
    make_sweep_drum("drum_tom", 880, 320, 26, {88, 72, 26, 0, 60}, {2, 22, 25, 8, 30}, false),
};

std::array<SynthPatch, kPatchCount> g_runtime_patches = kDefaultPatches;

struct PatchGmTarget {
    uint8_t channel;
    uint8_t program;
    uint8_t default_note;
};

constexpr std::array<PatchGmTarget, kPatchCount> kPatchGmTargets = {{
    {0, 80, 69},  // LeadSquare
    {0, 81, 69},  // LeadPulse
    {0, 38, 45},  // SynthBass
    {0, 0, 69},   // Pluck
    {0, 48, 60},  // Pad
    {9, 0, 36},   // DrumKick
    {9, 0, 38},   // DrumSnare
    {9, 0, 42},   // DrumHiHatClosed
    {9, 0, 46},   // DrumHiHatOpen
    {9, 0, 41},   // DrumTom
}};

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
    return (idx < kPatchCount) ? g_runtime_patches[idx] : g_runtime_patches[0];
}

const SynthPatch& get_default_synth_patch(PatchId id) {
    const size_t idx = static_cast<size_t>(id);
    return (idx < kPatchCount) ? kDefaultPatches[idx] : kDefaultPatches[0];
}

SynthPatch& get_mutable_synth_patch(PatchId id) {
    const size_t idx = static_cast<size_t>(id);
    return (idx < kPatchCount) ? g_runtime_patches[idx] : g_runtime_patches[0];
}

void reset_synth_patch(PatchId id) {
    const size_t idx = static_cast<size_t>(id);
    if (idx < kPatchCount) {
        g_runtime_patches[idx] = kDefaultPatches[idx];
    }
}

void reset_all_synth_patches() {
    g_runtime_patches = kDefaultPatches;
}

bool parse_patch_id(std::string_view token, PatchId& out) {
    if (token.empty()) {
        return false;
    }
    uint16_t num = 0;
    if (domain::parse_u16_range(token, 0, static_cast<uint16_t>(kPatchCount - 1), num)) {
        out = static_cast<PatchId>(num);
        return true;
    }
    for (size_t i = 0; i < kPatchCount; ++i) {
        if (domain::eq_ci(token, kDefaultPatches[i].name)) {
            out = static_cast<PatchId>(i);
            return true;
        }
    }
    return false;
}

const char* osc_mode_name(SynthOscMode mode) {
    switch (mode) {
        case SynthOscMode::Pulse:
            return "pulse";
        case SynthOscMode::SweepDown:
            return "sweep";
        case SynthOscMode::Noise:
            return "noise";
    }
    return "pulse";
}

void patch_to_gm_target(PatchId id, uint8_t& out_channel, uint8_t& out_program, uint8_t& out_default_note) {
    const size_t idx = static_cast<size_t>(id);
    const PatchGmTarget& target = (idx < kPatchCount) ? kPatchGmTargets[idx] : kPatchGmTargets[0];
    out_channel = target.channel;
    out_program = target.program;
    out_default_note = target.default_note;
}

PatchId patch_from_gm_program(uint8_t program, uint8_t channel) {
    if (channel == 9) {
        return PatchId::DrumKick;
    }
    if ((program >= 32 && program <= 39) || program == 87) {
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
    return static_cast<uint16_t>(std::clamp<uint32_t>(freq_hz, 200u, 20000u));
}

uint16_t evaluate_patch_envelope_q8(const SynthPatch& patch,
                                    uint64_t elapsed_us,
                                    bool released,
                                    uint64_t release_elapsed_us) {
    return sound_mod::adsr_envelope_q8(elapsed_us,
                                       patch.env.attack_ms,
                                       patch.env.decay_ms,
                                       patch.env.sustain_pct,
                                       released,
                                       release_elapsed_us,
                                       patch.env.release_ms);
}

uint32_t evaluate_patch_freq_hz(const SynthPatch& patch,
                                uint32_t base_freq_hz,
                                uint64_t elapsed_us,
                                uint8_t mod_wheel,
                                uint32_t& rng_state) {
    if (patch.osc_mode == SynthOscMode::SweepDown) {
        const uint64_t sweep_us = static_cast<uint64_t>(patch.sweep_ms) * 1000ULL;
        return static_cast<uint32_t>(
            domain::linear_ramp(patch.sweep_start_hz, patch.sweep_end_hz, elapsed_us, sweep_us));
    }

    if (patch.osc_mode == SynthOscMode::Noise) {
        const uint32_t min_hz = patch.sweep_start_hz;
        const uint32_t max_hz = std::max<uint32_t>(patch.sweep_end_hz, min_hz + 1u);
        return min_hz + (next_xorshift32(rng_state) % (max_hz - min_hz));
    }

    if (base_freq_hz == 0) {
        return 0;
    }

    int32_t permille_offset = sound_mod::onset_pitch_scoop_permille(
        elapsed_us, patch.onset_scoop_ms, patch.onset_scoop_permille);

    const uint32_t vib_depth = static_cast<uint32_t>(patch.vibrato_depth_permille) +
                               (static_cast<uint32_t>(mod_wheel) * 6u) / 127u;
    const uint64_t vib_delay_us = static_cast<uint64_t>(patch.vibrato_delay_ms) * 1000ULL;
    if (vib_depth > 0 && patch.vibrato_period_ms >= 40 && elapsed_us >= vib_delay_us) {
        permille_offset += sound_mod::triangle_lfo_bipolar(
            elapsed_us - vib_delay_us, patch.vibrato_period_ms, static_cast<int32_t>(vib_depth));
    }

    return sound_mod::apply_pitch_mod_hz(base_freq_hz, permille_offset);
}

uint8_t evaluate_patch_duty(const SynthPatch& patch, uint32_t freq_hz, uint64_t elapsed_us) {
    const uint64_t sweep_us = static_cast<uint64_t>(patch.filter.sweep_ms) * 1000ULL;
    int32_t base_duty = domain::linear_ramp(
        patch.filter.duty_start_pct, patch.filter.duty_sustain_pct, elapsed_us, sweep_us);

    if (patch.freq_compensate_duty) {
        const int32_t comp = compensated_note_duty(static_cast<uint16_t>(std::min<uint32_t>(freq_hz, 4000u)));
        base_duty = (base_duty + comp) / 2;
    }

    if (patch.filter.shimmer_depth > 0 && patch.filter.shimmer_period_ms >= 10) {
        base_duty += sound_mod::triangle_shimmer(
            elapsed_us, patch.filter.shimmer_period_ms, patch.filter.shimmer_depth);
    }

    return static_cast<uint8_t>(std::clamp<int32_t>(base_duty, 18, 98));
}

}  // namespace services
