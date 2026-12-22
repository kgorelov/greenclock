#include "services/night_mode_service.hpp"

namespace services {

void NightModeService::set_config(const NightModeConfig& config) {
    config_ = config;
}

void NightModeService::set_override(NightOverride mode) {
    override_ = mode;
    if (override_ == NightOverride::ForceOff) {
        active_ = false;
        woken_ = false;
    } else if (override_ == NightOverride::ForceOn) {
        active_ = true;
        woken_ = false;
    }
}

bool NightModeService::is_time_in_window(const NightModeConfig& cfg, int hour, int minute) {
    const int now_min = hour * 60 + minute;
    const int start_min = static_cast<int>(cfg.start_hour) * 60 + static_cast<int>(cfg.start_minute);
    const int end_min = static_cast<int>(cfg.end_hour) * 60 + static_cast<int>(cfg.end_minute);

    if (start_min == end_min) {
        return false;
    }
    if (start_min < end_min) {
        return now_min >= start_min && now_min < end_min;
    }
    // Overnight window (e.g., 23:00 -> 07:00)
    return now_min >= start_min || now_min < end_min;
}

void NightModeService::process(const drivers::DateTime* current_time, uint64_t now_us) {
    if (override_ == NightOverride::ForceOn) {
        active_ = true;
    } else if (override_ == NightOverride::ForceOff) {
        active_ = false;
    } else if (!config_.enabled || current_time == nullptr) {
        active_ = false;
    } else {
        active_ = is_time_in_window(config_, current_time->hour, current_time->minute);
    }

    if (!active_) {
        woken_ = false;
        return;
    }

    if (woken_ && now_us >= wake_expire_us_) {
        woken_ = false;
    }
}

bool NightModeService::wake_on_button(uint64_t now_us) {
    if (!active_) {
        return false;
    }
    const bool was_blanked = !woken_;
    woken_ = true;
    wake_expire_us_ = now_us + kWakeDurationUs;
    return was_blanked;
}

}  // namespace services
