#pragma once

#include <cstdint>

#include "drivers/pwm_piezo_driver.hpp"
#include "services/sound/sound_types.hpp"

namespace services {

class SoundEngine {
public:
    static constexpr uint8_t kMaxSegmentTransitionsPerUpdate = 8;
    // Empirically measured on Pico-Clock-Green GP14 active buzzer in Milestone 3:
    // < 45% duty at 2.4 kHz drops below oscillation threshold; 100% is full DC loud.
    static constexpr uint8_t kMinAudibleDutyPct = 48;
    static constexpr uint8_t kMaxAudibleDutyPct = 100;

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
    uint8_t compute_drive_duty(uint8_t nominal_duty_percent,
                               uint8_t volume_percent,
                               uint16_t env_q8,
                               uint64_t elapsed_us) const;

    drivers::IPiezoDriver& driver_;
    SoundPattern current_pattern_{};
    uint16_t segment_index_ = 0;
    uint64_t segment_start_us_ = 0;
    uint8_t volume_percent_ = 100;
    bool loop_ = false;
    bool active_ = false;
    EnvelopeMode envelope_mode_ = EnvelopeMode::None;
};

}  // namespace services
