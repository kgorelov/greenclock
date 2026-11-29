#pragma once

#include <cstdint>

namespace drivers {

class IBuzzer {
public:
    virtual void start_note(uint16_t freq_hz, uint8_t volume_percent) = 0;
    virtual void stop() = 0;
    virtual ~IBuzzer() = default;
};

/**
 * Non-blocking PWM buzzer driver on GP14 (PWM7_A) supporting note frequency
 * and duty-cycle volume scaling (10%..100%).
 */
class Buzzer final : public IBuzzer {
public:
    void begin();
    void start_note(uint16_t freq_hz, uint8_t volume_percent) override;
    void stop() override;
    bool is_active() const { return active_; }

private:
    uint32_t pwm_slice_ = 0;
    uint32_t pwm_channel_ = 0;
    bool active_ = false;
    uint16_t last_freq_hz_ = 0;
    uint8_t last_volume_percent_ = 0;
};

}  // namespace drivers
