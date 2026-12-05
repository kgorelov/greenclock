#include "services/sound/modulation.hpp"

#include <algorithm>

namespace services::sound_mod {

int32_t triangle_lfo_bipolar(uint64_t active_us, uint32_t period_ms, int32_t amplitude) {
    if (amplitude == 0 || period_ms < 4) {
        return 0;
    }
    const uint32_t q = period_ms / 4u;
    if (q == 0) {
        return 0;
    }
    const uint32_t phase_ms = static_cast<uint32_t>((active_us / 1000ULL) % period_ms);
    int32_t tri = 0;
    if (phase_ms < q) {
        tri = static_cast<int32_t>(phase_ms);
    } else if (phase_ms < 3u * q) {
        tri = static_cast<int32_t>(2u * q) - static_cast<int32_t>(phase_ms);
    } else {
        tri = static_cast<int32_t>(phase_ms) - static_cast<int32_t>(period_ms);
    }
    return (tri * amplitude) / static_cast<int32_t>(q);
}

int32_t triangle_shimmer(uint64_t elapsed_us, uint32_t period_ms, int32_t depth) {
    if (depth == 0 || period_ms < 2) {
        return 0;
    }
    const uint32_t half = period_ms / 2u;
    const uint32_t phase_ms = static_cast<uint32_t>((elapsed_us / 1000ULL) % period_ms);
    if (phase_ms < half) {
        return static_cast<int32_t>(phase_ms * static_cast<uint32_t>(depth * 2) / half) - depth;
    }
    return depth - static_cast<int32_t>((phase_ms - half) * static_cast<uint32_t>(depth * 2) / half);
}

int32_t onset_pitch_scoop_permille(uint64_t elapsed_us, uint16_t scoop_ms, int8_t scoop_permille) {
    if (scoop_permille == 0 || scoop_ms == 0) {
        return 0;
    }
    const uint64_t scoop_us = static_cast<uint64_t>(scoop_ms) * 1000ULL;
    if (elapsed_us >= scoop_us) {
        return 0;
    }
    const int32_t remaining = static_cast<int32_t>(scoop_us - elapsed_us);
    return (static_cast<int32_t>(scoop_permille) * remaining) / static_cast<int32_t>(scoop_us);
}

uint32_t apply_pitch_mod_hz(uint32_t base_freq_hz, int32_t permille_offset) {
    if (base_freq_hz == 0 || permille_offset == 0) {
        return base_freq_hz;
    }
    const int32_t delta_hz = (static_cast<int32_t>(base_freq_hz) * permille_offset) / 1000;
    const int32_t adjusted = static_cast<int32_t>(base_freq_hz) + delta_hz;
    return (adjusted >= 200) ? static_cast<uint32_t>(adjusted) : 200u;
}

uint16_t adsr_envelope_q8(uint64_t elapsed_us,
                          uint16_t attack_ms,
                          uint16_t decay_ms,
                          uint8_t sustain_pct,
                          bool released,
                          uint64_t release_elapsed_us,
                          uint16_t release_ms) {
    const uint64_t attack_us = static_cast<uint64_t>(attack_ms) * 1000ULL;
    const uint64_t decay_us = static_cast<uint64_t>(decay_ms) * 1000ULL;
    const uint64_t release_us = static_cast<uint64_t>(release_ms) * 1000ULL;
    const uint16_t sustain_q8 =
        static_cast<uint16_t>((static_cast<uint32_t>(sustain_pct) * 256u + 50u) / 100u);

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

}  // namespace services::sound_mod
