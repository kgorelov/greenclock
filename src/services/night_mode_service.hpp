#pragma once

#include <cstdint>

#include "drivers/ds3231_codec.hpp"
#include "services/brightness_service.hpp"
#include "services/config_codec.hpp"

namespace services {

enum class NightOverride : uint8_t {
    Auto = 0,
    ForceOn = 1,
    ForceOff = 2,
};

/**
 * Evaluates scheduled or forced Night Mode, manages temporary 10% brightness
 * wakes on button presses, and suppresses button feedback sounds while active.
 */
class NightModeService {
public:
    static constexpr uint64_t kWakeDurationUs = 15'000'000;
    static constexpr uint8_t kWakeBrightnessPercent = 10;

    void set_config(const NightModeConfig& config);
    const NightModeConfig& config() const { return config_; }

    void set_override(NightOverride mode);
    NightOverride override_mode() const { return override_; }

    void process(const drivers::DateTime* current_time, uint64_t now_us);

    /**
     * Call on a button Press when Night Mode is blanking the screen.
     * Returns true if the press was consumed solely to wake the screen.
     */
    bool wake_on_button(uint64_t now_us);

    bool is_active() const { return active_; }
    bool is_screen_blanked() const { return active_ && !woken_; }
    bool is_screen_dimmed_wake() const { return active_ && woken_; }
    bool is_quiet_active() const { return active_; }
    NightBrightnessState brightness_state() const {
        if (!active_) {
            return NightBrightnessState::Normal;
        }
        return woken_ ? NightBrightnessState::WakeDim10 : NightBrightnessState::Blanked;
    }

    static bool is_time_in_window(const NightModeConfig& cfg, int hour, int minute);

private:
    NightModeConfig config_{};
    NightOverride override_ = NightOverride::Auto;
    bool active_ = false;
    bool woken_ = false;
    uint64_t wake_expire_us_ = 0;
};

}  // namespace services
