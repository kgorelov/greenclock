#pragma once

#include <cstdint>

#include "drivers/pwm_piezo_driver.hpp"
#include "services/sound/midi_player.hpp"
#include "services/sound/sound_types.hpp"

namespace services {

class SoundEngine {
public:
    static constexpr uint8_t kMaxSegmentTransitionsPerUpdate = 8;
    // Empirically measured on Pico-Clock-Green GP14 active buzzer:
    // Turn-on pulse threshold is ~195 us (47% at 2400 Hz, 18% at 880 Hz);
    // 100% is full DC loud.
    static constexpr uint16_t kMinPulseWidthUs = 195;
    static constexpr uint8_t kMinAudibleDutyPct = 12;
    static constexpr uint8_t kMaxAudibleDutyPct = 100;

    static constexpr uint8_t min_audible_duty_for_freq(uint32_t freq_hz) {
        if (freq_hz == 0) {
            return kMinAudibleDutyPct;
        }
        const uint32_t pct = (static_cast<uint32_t>(kMinPulseWidthUs) * freq_hz + 9999u) / 10000u;
        if (pct < kMinAudibleDutyPct) {
            return kMinAudibleDutyPct;
        }
        if (pct > 48u) {
            return 48u;
        }
        return static_cast<uint8_t>(pct);
    }

    explicit SoundEngine(drivers::IPiezoDriver& driver);

    bool request(const SoundPattern& pattern,
                 bool loop,
                 uint8_t volume_percent,
                 uint64_t now_us);

    void process(uint64_t now_us);
    void stop();

    void set_envelope_mode(EnvelopeMode mode) { envelope_mode_ = mode; }
    EnvelopeMode envelope_mode() const { return envelope_mode_; }

    bool is_playing() const { return active_; }
    SoundPriority active_priority() const {
        return active_ ? current_pattern_.priority : SoundPriority::None;
    }

private:
    void process_midi(uint64_t now_us);
    void process_segments(uint64_t now_us);
    bool advance_segment_cursor(uint64_t now_us);
    uint8_t compute_drive_duty(uint32_t freq_hz,
                               uint8_t nominal_duty_percent,
                               uint8_t volume_percent,
                               uint16_t env_q8,
                               uint64_t elapsed_us) const;

    drivers::IPiezoDriver& driver_;
    MidiPlayer midi_player_{};
    SoundPattern current_pattern_{};
    uint16_t segment_index_ = 0;
    uint64_t segment_start_us_ = 0;
    uint8_t volume_percent_ = 100;
    bool loop_ = false;
    bool active_ = false;
    EnvelopeMode envelope_mode_ = EnvelopeMode::DutyRamp;
};

}  // namespace services
