#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace services {

enum class SynthOscMode : uint8_t {
    Pulse = 0,      // Pitched oscillator with optional scoop, pitch bend, and vibrato
    SweepDown = 1,  // Pitch envelope sweeping downward (kick, tom, synth zap)
    Noise = 2,      // Deterministic LFSR frequency jitter (snare, hi-hat, crash)
};

enum class PatchId : uint8_t {
    LeadSquare = 0,
    LeadPulse = 1,
    SynthBass = 2,
    Pluck = 3,
    Pad = 4,
    DrumKick = 5,
    DrumSnare = 6,
    DrumHiHatClosed = 7,
    DrumHiHatOpen = 8,
    DrumTom = 9,
};

struct SynthEnvelope {
    uint16_t attack_ms = 8;
    uint16_t decay_ms = 100;
    uint8_t sustain_pct = 80;     // 0..100
    uint16_t release_ms = 30;
    uint16_t max_duration_ms = 0; // 0 = held until Note Off; >0 = one-shot gate
};

// PWM harmonic filter approximation: sweeps duty cycle (brightness/harmonic balance)
// and optionally applies subtle PWM shimmer.
struct SynthFilter {
    uint8_t duty_start_pct = 45;
    uint8_t duty_sustain_pct = 62;
    uint16_t sweep_ms = 120;
    uint8_t shimmer_depth = 0;
    uint16_t shimmer_period_ms = 60;
};

struct SynthPatch {
    const char* name = "lead";
    SynthOscMode osc_mode = SynthOscMode::Pulse;
    uint8_t priority = 3;
    uint16_t sweep_start_hz = 0;
    uint16_t sweep_end_hz = 0;
    uint16_t sweep_ms = 0;
    int8_t onset_scoop_permille = 0;
    uint16_t onset_scoop_ms = 0;
    uint8_t vibrato_depth_permille = 0;
    uint16_t vibrato_delay_ms = 0;
    uint16_t vibrato_period_ms = 160;
    SynthFilter filter{};
    SynthEnvelope env{};
    bool freq_compensate_duty = true;
    bool is_bass = false;
};

inline constexpr size_t kPatchCount = 10;

const SynthPatch& get_synth_patch(PatchId id);
const SynthPatch& get_default_synth_patch(PatchId id);
SynthPatch& get_mutable_synth_patch(PatchId id);
void reset_synth_patch(PatchId id);
void reset_all_synth_patches();
bool parse_patch_id(std::string_view token, PatchId& out);
const char* osc_mode_name(SynthOscMode mode);
void patch_to_gm_target(PatchId id, uint8_t& out_channel, uint8_t& out_program, uint8_t& out_default_note);
PatchId patch_from_gm_program(uint8_t program, uint8_t channel);
PatchId patch_from_gm_drum(uint8_t midi_note);

// Converts a MIDI note (0..127) + pitch bend in cents (-200..+200) to Hz.
// If fold_to_piezo_range is true, low notes below ~247 Hz are folded up by octaves
// so basslines remain audible and warm on the onboard piezo transducer.
uint16_t midi_note_to_freq_hz(uint8_t midi_note, int16_t bend_cents, bool fold_to_piezo_range);

uint16_t evaluate_patch_envelope_q8(const SynthPatch& patch,
                                    uint64_t elapsed_us,
                                    bool released,
                                    uint64_t release_elapsed_us);

uint32_t evaluate_patch_freq_hz(const SynthPatch& patch,
                                uint32_t base_freq_hz,
                                uint64_t elapsed_us,
                                uint8_t mod_wheel,
                                uint32_t& rng_state);

uint8_t evaluate_patch_duty(const SynthPatch& patch,
                            uint32_t freq_hz,
                            uint64_t elapsed_us);

}  // namespace services
