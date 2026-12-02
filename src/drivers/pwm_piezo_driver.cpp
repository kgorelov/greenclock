#include "drivers/pwm_piezo_driver.hpp"

#include "board_pico_clock_green.hpp"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"

namespace drivers {

// -----------------------------------------------------------------------------
// RP2040 PWM Slice Ownership Note:
// - Buzzer pin GP14 maps to PWM Slice 7, Channel A (PWM7_A).
// - GP15 (board::kPinButtonSelect) shares Slice 7 (PWM7_B), but is configured
//   strictly as a GPIO_FUNC_SIO digital input with pull-up by Buttons::begin().
// - DisplayMatrix OE (GP13) uses PWM Slice 6, Channel B (PWM6_B).
// - Because Slice 7 runs in PWM_DIV_FREE_RUNNING mode and GP15 never selects
//   GPIO_FUNC_PWM, PwmPiezoDriver owns PWM Slice 7 with zero cross-channel
//   interference.
// -----------------------------------------------------------------------------

void PwmPiezoDriver::init() {
    pwm_slice_ = pwm_gpio_to_slice_num(board::kPinBuzzer);
    pwm_channel_ = pwm_gpio_to_channel(board::kPinBuzzer);

    gpio_init(board::kPinBuzzer);
    gpio_put(board::kPinBuzzer, 0);
    gpio_set_dir(board::kPinBuzzer, GPIO_OUT);

    pwm_config cfg = pwm_get_default_config();
    pwm_init(pwm_slice_, &cfg, false);

    silence();
}

void PwmPiezoDriver::set_tone(uint32_t frequency_hz, uint8_t duty_percent) {
    if (duty_percent > 100) {
        duty_percent = 100;
    }

    const uint32_t sys_hz = clock_get_hz(clk_sys);
    const PwmToneParams params = compute_tone_params(sys_hz, frequency_hz, duty_percent);
    if (!params.valid) {
        silence();
        return;
    }

    if (params.dc_high) {
        if (active_ && dc_high_) {
            last_freq_hz_ = frequency_hz;
            last_duty_percent_ = 100;
            return;
        }
        gpio_put(board::kPinBuzzer, 1);
        gpio_set_function(board::kPinBuzzer, GPIO_FUNC_SIO);
        pwm_set_chan_level(pwm_slice_, pwm_channel_, 0);
        pwm_set_enabled(pwm_slice_, false);

        active_ = true;
        dc_high_ = true;
        last_freq_hz_ = frequency_hz;
        last_duty_percent_ = 100;
        last_div_q4_ = 0;
        return;
    }

    if (active_ && !dc_high_ &&
        frequency_hz == last_freq_hz_ && duty_percent == last_duty_percent_) {
        return;
    }

    const uint16_t div_q4 =
        static_cast<uint16_t>((static_cast<uint16_t>(params.div_int) << 4u) | params.div_frac4);

    if (!active_ || dc_high_) {
        // Starting from idle or DC mode: slice is stopped, so TOP and CC latch immediately.
        gpio_put(board::kPinBuzzer, 0);
        pwm_set_counter(pwm_slice_, 0);
        pwm_set_clkdiv_int_frac(pwm_slice_, params.div_int, params.div_frac4);
        pwm_set_wrap(pwm_slice_, params.wrap);
        pwm_set_chan_level(pwm_slice_, pwm_channel_, params.level);
        pwm_set_enabled(pwm_slice_, true);
        gpio_set_function(board::kPinBuzzer, GPIO_FUNC_PWM);
    } else {
        // Already running PWM: do NOT reset PWM_CTR so double-buffered TOP and CC
        // latch glitch-free at the next counter wrap without cycle truncation clicks.
        if (div_q4 != last_div_q4_) {
            pwm_set_clkdiv_int_frac(pwm_slice_, params.div_int, params.div_frac4);
        }
        pwm_set_wrap(pwm_slice_, params.wrap);
        pwm_set_chan_level(pwm_slice_, pwm_channel_, params.level);
    }

    active_ = true;
    dc_high_ = false;
    last_freq_hz_ = frequency_hz;
    last_duty_percent_ = duty_percent;
    last_div_q4_ = div_q4;
}

void PwmPiezoDriver::silence() {
    gpio_put(board::kPinBuzzer, 0);
    gpio_set_function(board::kPinBuzzer, GPIO_FUNC_SIO);
    pwm_set_chan_level(pwm_slice_, pwm_channel_, 0);
    pwm_set_enabled(pwm_slice_, false);

    active_ = false;
    dc_high_ = false;
    last_freq_hz_ = 0;
    last_duty_percent_ = 0;
    last_div_q4_ = 0;
}

}  // namespace drivers
