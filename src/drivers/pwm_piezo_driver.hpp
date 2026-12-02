#pragma once

#include <cstdint>

namespace drivers {

class IPiezoDriver {
public:
    virtual void set_tone(uint32_t frequency_hz, uint8_t duty_percent) = 0;
    virtual void silence() = 0;
    virtual ~IPiezoDriver() = default;
};

struct PwmToneParams {
    bool valid = false;
    bool dc_high = false;
    uint8_t div_int = 1;
    uint8_t div_frac4 = 0;
    uint16_t wrap = 0;
    uint16_t level = 0;
};

/**
 * Non-blocking RP2040 PWM piezo driver owning GP14 (PWM7_A / Slice 7).
 *
 * Kept free of Pico SDK headers so host unit tests can include IPiezoDriver
 * and verify divider/wrap calculations directly with g++.
 */
class PwmPiezoDriver final : public IPiezoDriver {
public:
    static constexpr uint32_t kMinFrequencyHz = 200;
    static constexpr uint32_t kMaxFrequencyHz = 50'000;

    static constexpr PwmToneParams compute_tone_params(uint32_t sys_hz,
                                                       uint32_t frequency_hz,
                                                       uint8_t duty_percent) {
        PwmToneParams out{};
        if (sys_hz == 0 || duty_percent == 0 ||
            frequency_hz < kMinFrequencyHz || frequency_hz > kMaxFrequencyHz) {
            return out;
        }

        if (duty_percent >= 100) {
            out.valid = true;
            out.dc_high = true;
            return out;
        }

        // PWM frequency = sys_hz / ((div_q4 / 16) * (wrap + 1))
        // Choose minimal 8.4 fixed-point divider (div_q4 >= 16) so period_counts <= 65536.
        // Across 1908..50000 Hz at 125 MHz, div_q4 == 16 (exact integer div = 1).
        constexpr uint64_t kMaxPeriodCounts = 65536ULL;
        constexpr uint32_t kMinDivQ4 = 16u;    // 1.0
        constexpr uint32_t kMaxDivQ4 = 4095u;  // 255 + 15/16

        const uint64_t scaled_sys = static_cast<uint64_t>(sys_hz) * 16ULL;
        const uint64_t max_span = static_cast<uint64_t>(frequency_hz) * kMaxPeriodCounts;

        uint64_t div_q4_u64 = (scaled_sys + max_span - 1ULL) / max_span;
        if (div_q4_u64 < kMinDivQ4) {
            div_q4_u64 = kMinDivQ4;
        } else if (div_q4_u64 > kMaxDivQ4) {
            div_q4_u64 = kMaxDivQ4;
        }
        uint32_t div_q4 = static_cast<uint32_t>(div_q4_u64);

        uint64_t denom = static_cast<uint64_t>(div_q4) * static_cast<uint64_t>(frequency_hz);
        uint64_t period_counts = (scaled_sys + (denom / 2ULL)) / denom;
        if (period_counts > kMaxPeriodCounts && div_q4 < kMaxDivQ4) {
            ++div_q4;
            denom = static_cast<uint64_t>(div_q4) * static_cast<uint64_t>(frequency_hz);
            period_counts = (scaled_sys + (denom / 2ULL)) / denom;
        }
        if (period_counts < 2ULL) {
            period_counts = 2ULL;
        } else if (period_counts > kMaxPeriodCounts) {
            period_counts = kMaxPeriodCounts;
        }

        const uint16_t wrap = static_cast<uint16_t>(period_counts - 1ULL);
        uint64_t level = (period_counts * static_cast<uint64_t>(duty_percent) + 50ULL) / 100ULL;
        if (level < 1ULL) {
            level = 1ULL;
        } else if (level > static_cast<uint64_t>(wrap)) {
            level = static_cast<uint64_t>(wrap);
        }

        out.valid = true;
        out.dc_high = false;
        out.div_int = static_cast<uint8_t>(div_q4 >> 4u);
        out.div_frac4 = static_cast<uint8_t>(div_q4 & 0x0Fu);
        out.wrap = wrap;
        out.level = static_cast<uint16_t>(level);
        return out;
    }

    void init();
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override;
    void silence() override;
    bool is_active() const { return active_; }

private:
    uint32_t pwm_slice_ = 0;
    uint32_t pwm_channel_ = 0;
    bool active_ = false;
    bool dc_high_ = false;
    uint32_t last_freq_hz_ = 0;
    uint8_t last_duty_percent_ = 0;
    uint16_t last_div_q4_ = 0;
};

}  // namespace drivers
