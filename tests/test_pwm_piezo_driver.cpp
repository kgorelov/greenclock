#include <cassert>
#include <cmath>
#include <cstdio>

#include "drivers/pwm_piezo_driver.hpp"

using drivers::IPiezoDriver;
using drivers::PwmPiezoDriver;
using drivers::PwmToneParams;

namespace {

class MockPiezoDriver final : public IPiezoDriver {
public:
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override {
        active = (frequency_hz > 0 && duty_percent > 0);
        last_freq_hz = frequency_hz;
        last_duty_percent = duty_percent;
    }

    void silence() override {
        active = false;
        last_freq_hz = 0;
        last_duty_percent = 0;
    }

    bool active = false;
    uint32_t last_freq_hz = 0;
    uint8_t last_duty_percent = 0;
};

double actual_frequency_hz(uint32_t sys_hz, const PwmToneParams& p) {
    const double div = static_cast<double>(p.div_int) + static_cast<double>(p.div_frac4) / 16.0;
    const double period = static_cast<double>(p.wrap) + 1.0;
    return static_cast<double>(sys_hz) / (div * period);
}

void test_validation_and_dc_passthrough() {
    constexpr uint32_t kSysHz = 125'000'000;

    // Zero frequency or zero duty -> invalid (silences driver).
    assert(!PwmPiezoDriver::compute_tone_params(kSysHz, 0, 50).valid);
    assert(!PwmPiezoDriver::compute_tone_params(kSysHz, 2400, 0).valid);
    assert(!PwmPiezoDriver::compute_tone_params(0, 2400, 50).valid);

    // Out-of-bounds frequencies (< 200 Hz or > 50 kHz) -> invalid.
    assert(!PwmPiezoDriver::compute_tone_params(kSysHz, 199, 50).valid);
    assert(!PwmPiezoDriver::compute_tone_params(kSysHz, 50'001, 50).valid);

    // Boundary frequencies are valid.
    assert(PwmPiezoDriver::compute_tone_params(kSysHz, 200, 50).valid);
    assert(PwmPiezoDriver::compute_tone_params(kSysHz, 50'000, 50).valid);

    // 100% duty (and >= 100%) selects clean SIO DC-high passthrough.
    const PwmToneParams dc = PwmPiezoDriver::compute_tone_params(kSysHz, 2400, 100);
    assert(dc.valid);
    assert(dc.dc_high);
}

void test_resonant_band_and_divider_precision() {
    constexpr uint32_t kSysHz = 125'000'000;

    // Nominal 2.4 kHz @ 125 MHz: div = 1.0, wrap = 52082, 50% level = 26042.
    constexpr PwmToneParams p2400 = PwmPiezoDriver::compute_tone_params(kSysHz, 2400, 50);
    static_assert(p2400.valid && !p2400.dc_high);
    static_assert(p2400.div_int == 1 && p2400.div_frac4 == 0);
    static_assert(p2400.wrap == 52082);
    static_assert(p2400.level == 26042);

    // Entire >= 1908 Hz range uses exact integer divider 1.0 (zero fractional jitter).
    const PwmToneParams p1908 = PwmPiezoDriver::compute_tone_params(kSysHz, 1908, 50);
    assert(p1908.valid && p1908.div_int == 1 && p1908.div_frac4 == 0);
    assert(p1908.wrap == 65513);

    // Just below 1908 Hz steps cleanly to 1 + 1/16 while keeping high 16-bit wrap resolution.
    const PwmToneParams p1907 = PwmPiezoDriver::compute_tone_params(kSysHz, 1907, 50);
    assert(p1907.valid && p1907.div_int == 1 && p1907.div_frac4 == 1);
    assert(p1907.wrap > 60000);

    // Frequency accuracy across 200 Hz .. 50 kHz and alternate clk_sys (e.g. 133 MHz, 48 MHz).
    const uint32_t sys_clocks[] = {48'000'000u, 125'000'000u, 133'000'000u};
    const uint32_t test_freqs[] = {200u, 440u, 1000u, 1907u, 1908u, 2200u, 2400u, 32000u, 50000u};
    for (uint32_t sys_hz : sys_clocks) {
        for (uint32_t f : test_freqs) {
            const PwmToneParams p = PwmPiezoDriver::compute_tone_params(sys_hz, f, 50);
            assert(p.valid && !p.dc_high);
            const double actual = actual_frequency_hz(sys_hz, p);
            const double rel_err = std::fabs(actual - static_cast<double>(f)) / static_cast<double>(f);
            assert(rel_err < 0.001);  // Better than 0.1% across all frequencies!
        }
    }

    // Monotonic compare levels from 1% to 99% duty at 2400 Hz.
    uint16_t prev_level = 0;
    for (uint8_t duty = 1; duty <= 99; ++duty) {
        const PwmToneParams p = PwmPiezoDriver::compute_tone_params(kSysHz, 2400, duty);
        assert(p.valid && !p.dc_high);
        assert(p.level >= 1 && p.level <= p.wrap);
        assert(p.level > prev_level);
        prev_level = p.level;
    }
}

void test_mock_interface() {
    MockPiezoDriver mock;
    IPiezoDriver& drv = mock;
    drv.set_tone(2200, 35);
    assert(mock.active && mock.last_freq_hz == 2200 && mock.last_duty_percent == 35);
    drv.silence();
    assert(!mock.active);
}

}  // namespace

int main() {
    test_validation_and_dc_passthrough();
    test_resonant_band_and_divider_precision();
    test_mock_interface();

    std::printf("All PwmPiezoDriver host tests passed.\n");
    return 0;
}
