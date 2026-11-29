#include "drivers/buzzer.hpp"

#include "board_pico_clock_green.hpp"
#include "hardware/gpio.h"
#include "hardware/pwm.h"

namespace drivers {

namespace {

// 125 MHz / 100 = 1.25 MHz PWM counter clock; supports ~20 Hz .. 20 kHz in 16-bit TOP.
constexpr uint32_t kBuzzerPwmClkDiv = 100;
constexpr uint32_t kBuzzerPwmClockHz = 1'250'000;

}  // namespace

void Buzzer::begin() {
    pwm_slice_ = pwm_gpio_to_slice_num(board::kPinBuzzer);
    pwm_channel_ = pwm_gpio_to_channel(board::kPinBuzzer);

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_clkdiv_int(&cfg, kBuzzerPwmClkDiv);
    pwm_config_set_wrap(&cfg, 1000);
    pwm_init(pwm_slice_, &cfg, false);

    gpio_init(board::kPinBuzzer);
    gpio_put(board::kPinBuzzer, 0);
    gpio_set_dir(board::kPinBuzzer, GPIO_OUT);
    active_ = false;
    last_freq_hz_ = 0;
    last_volume_percent_ = 0;
}

void Buzzer::start_note(uint16_t freq_hz, uint8_t volume_percent) {
    if (freq_hz == 0 || volume_percent == 0) {
        stop();
        return;
    }
    if (volume_percent > 100) {
        volume_percent = 100;
    }
    if (active_ && freq_hz == last_freq_hz_ && volume_percent == last_volume_percent_) {
        return;
    }

    uint32_t top = (kBuzzerPwmClockHz / freq_hz);
    if (top > 0) {
        top -= 1;
    }
    if (top < 10) {
        top = 10;
    } else if (top > 65535) {
        top = 65535;
    }

    // 50% duty cycle is maximum acoustic power for a square wave; scale by volume_percent.
    uint32_t level = ((top / 2u) * volume_percent) / 100u;
    if (level == 0) {
        level = 1;
    }

    // Reset counter if new TOP is below current counter to avoid waiting a full 16-bit wrap.
    if (pwm_get_counter(pwm_slice_) >= top) {
        pwm_set_counter(pwm_slice_, 0);
    }
    pwm_set_wrap(pwm_slice_, static_cast<uint16_t>(top));
    pwm_set_chan_level(pwm_slice_, pwm_channel_, static_cast<uint16_t>(level));
    pwm_set_enabled(pwm_slice_, true);
    gpio_set_function(board::kPinBuzzer, GPIO_FUNC_PWM);
    active_ = true;
    last_freq_hz_ = freq_hz;
    last_volume_percent_ = volume_percent;
}

void Buzzer::stop() {
    if (!active_) {
        return;
    }
    pwm_set_chan_level(pwm_slice_, pwm_channel_, 0);
    pwm_set_enabled(pwm_slice_, false);
    gpio_set_function(board::kPinBuzzer, GPIO_FUNC_SIO);
    gpio_put(board::kPinBuzzer, 0);
    active_ = false;
    last_freq_hz_ = 0;
    last_volume_percent_ = 0;
}

}  // namespace drivers
