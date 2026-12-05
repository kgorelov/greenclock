#pragma once

#include <cstdint>

namespace services::sound_mod {

/**
 * Bipolar triangle LFO: 0 -> +amplitude -> 0 -> -amplitude -> 0 over period_ms.
 */
int32_t triangle_lfo_bipolar(uint64_t active_us, uint32_t period_ms, int32_t amplitude);

/**
 * Shimmer triangle LFO: -depth -> +depth -> -depth over period_ms.
 */
int32_t triangle_shimmer(uint64_t elapsed_us, uint32_t period_ms, int32_t depth);

/**
 * Linearly decaying onset pitch scoop in permille over scoop_ms.
 */
int32_t onset_pitch_scoop_permille(uint64_t elapsed_us, uint16_t scoop_ms, int8_t scoop_permille);

/**
 * Applies a permille pitch offset to base_freq_hz, clamped to >= 200 Hz.
 */
uint32_t apply_pitch_mod_hz(uint32_t base_freq_hz, int32_t permille_offset);

/**
 * Computes ADSR envelope gain in Q8 [0..256].
 */
uint16_t adsr_envelope_q8(uint64_t elapsed_us,
                          uint16_t attack_ms,
                          uint16_t decay_ms,
                          uint8_t sustain_pct,
                          bool released,
                          uint64_t release_elapsed_us,
                          uint16_t release_ms);

}  // namespace services::sound_mod
