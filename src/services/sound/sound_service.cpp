#include "services/sound/sound_service.hpp"

#include <algorithm>
#include <cctype>

namespace services {

namespace {

bool eq_ci(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

uint8_t clamp_duty(uint8_t duty_percent) {
    return std::min<uint8_t>(duty_percent, 100);
}

}  // namespace

SoundService::SoundService(drivers::IPiezoDriver& driver) : engine_(driver) {}

void SoundService::set_volume_percent(uint8_t percent) {
    if (percent < 10) {
        percent = 10;
    } else if (percent > 100) {
        percent = 100;
    }
    volume_percent_ = percent;
}

void SoundService::set_alarm_melody(uint8_t index) {
    alarm_melody_ = (index < kAlarmPatternCount) ? index : 0;
}

const char* SoundService::melody_name(uint8_t index) {
    return sound_patterns::alarm_name(index);
}

void SoundService::play_ui_tick(uint64_t now_us) {
    if (!ui_muted_) {
        engine_.request(sound_patterns::ui_tick(), false, volume_percent_, now_us);
    }
}

void SoundService::play_ui_navigate(uint64_t now_us) {
    if (!ui_muted_) {
        engine_.request(sound_patterns::ui_navigate(), false, volume_percent_, now_us);
    }
}

void SoundService::play_ui_confirm(uint64_t now_us) {
    if (!ui_muted_) {
        engine_.request(sound_patterns::ui_confirm(), false, volume_percent_, now_us);
    }
}

void SoundService::play_ui_reject(uint64_t now_us) {
    if (!ui_muted_) {
        engine_.request(sound_patterns::ui_reject(), false, volume_percent_, now_us);
    }
}

void SoundService::play_volume_sample(uint64_t now_us) {
    engine_.request(sound_patterns::volume_sample(), false, volume_percent_, now_us);
}

void SoundService::play_hourly_chime(uint64_t now_us) {
    engine_.request(sound_patterns::hourly_chime(), false, volume_percent_, now_us);
}

void SoundService::play_melody_preview(uint8_t index, uint64_t now_us) {
    engine_.request(sound_patterns::alarm_preview_pattern(index), false, volume_percent_, now_us);
}

void SoundService::play_alarm(uint64_t now_us) {
    engine_.request(sound_patterns::alarm_pattern(alarm_melody_), true, volume_percent_, now_us);
}

void SoundService::stop_alarm() {
    if (engine_.active_priority() == SoundPriority::Alarm) {
        engine_.stop();
    }
}

void SoundService::stop_all() {
    engine_.stop();
}

void SoundService::diag_dc(uint16_t duration_ms, uint64_t now_us) {
    diag_segments_[0] = {SegmentType::Tone, 2400, 2400, duration_ms, 0, 0, 100};
    play_diag_segments(1, now_us);
}

void SoundService::diag_tone(uint16_t freq_hz,
                             uint8_t duty_percent,
                             uint16_t duration_ms,
                             uint64_t now_us) {
    diag_segments_[0] = {
        SegmentType::Tone, freq_hz, freq_hz, duration_ms, 0, 0, clamp_duty(duty_percent)};
    play_diag_segments(1, now_us);
}

void SoundService::diag_burst(uint16_t freq_hz,
                              uint8_t duty_percent,
                              uint16_t on_ms,
                              uint16_t off_ms,
                              uint8_t count,
                              uint64_t now_us) {
    if (count == 0 || on_ms == 0) {
        return;
    }
    const uint8_t max_bursts = static_cast<uint8_t>(diag_segments_.size() / 2u);
    const uint8_t n = std::min(count, max_bursts);
    const uint8_t duty = clamp_duty(duty_percent);

    uint8_t idx = 0;
    for (uint8_t i = 0; i < n; ++i) {
        diag_segments_[idx++] = {SegmentType::Tone, freq_hz, freq_hz, on_ms, 0, 0, duty};
        if (off_ms > 0 && (i + 1u) < n) {
            diag_segments_[idx++] = {SegmentType::Silence, 0, 0, off_ms, 0, 0, 0};
        }
    }
    play_diag_segments(idx, now_us);
}

void SoundService::diag_sweep(uint16_t start_hz,
                              uint16_t end_hz,
                              uint8_t duty_percent,
                              uint16_t duration_ms,
                              uint64_t now_us) {
    diag_segments_[0] = {
        SegmentType::Tone, start_hz, end_hz, duration_ms, 0, 0, clamp_duty(duty_percent)};
    play_diag_segments(1, now_us);
}

bool SoundService::diag_suite(const char* name, uint64_t now_us) {
    if (eq_ci(name, "freq")) {
        static constexpr std::array<uint16_t, 8> kFreqs = {
            1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000};
        uint8_t idx = 0;
        for (size_t i = 0; i < kFreqs.size(); ++i) {
            diag_segments_[idx++] = {SegmentType::Tone, kFreqs[i], kFreqs[i], 80, 0, 0, 50};
            if (i + 1u < kFreqs.size()) {
                diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 400, 0, 0, 0};
            }
        }
        play_diag_segments(idx, now_us);
        return true;
    }

    if (eq_ci(name, "duty")) {
        static constexpr std::array<uint8_t, 8> kDuties = {50, 40, 30, 25, 20, 15, 10, 5};
        uint8_t idx = 0;
        for (size_t i = 0; i < kDuties.size(); ++i) {
            diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 120, 0, 0, kDuties[i]};
            if (i + 1u < kDuties.size()) {
                diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
            }
        }
        play_diag_segments(idx, now_us);
        return true;
    }

    if (eq_ci(name, "burst")) {
        // Compare 20/40 ms, 40/80 ms, 80/120 ms burst pairs at 2400 Hz, 50% duty.
        uint8_t idx = 0;
        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 20, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 40, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 20, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 450, 0, 0, 0};

        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 40, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 80, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 40, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 450, 0, 0, 0};

        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 80, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 120, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 80, 0, 0, 50};
        play_diag_segments(idx, now_us);
        return true;
    }

    if (eq_ci(name, "move")) {
        // Constant pitch, upward sweep, downward sweep, nearby two-tone alternation.
        uint8_t idx = 0;
        diag_segments_[idx++] = {SegmentType::Tone, 2400, 2400, 150, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2000, 2500, 150, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2500, 2000, 150, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        diag_segments_[idx++] = {SegmentType::Tone, 2150, 2150, 75, 0, 0, 50};
        diag_segments_[idx++] = {SegmentType::Tone, 2450, 2450, 75, 0, 0, 50};
        play_diag_segments(idx, now_us);
        return true;
    }

    return false;
}

void SoundService::play_diag_segments(uint8_t count, uint64_t now_us) {
    if (count == 0) {
        return;
    }
    const SoundPattern pattern{diag_segments_.data(), count, SoundPriority::Preview, true};
    engine_.request(pattern, false, 100, now_us);
}

}  // namespace services
