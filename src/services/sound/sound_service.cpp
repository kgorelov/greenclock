#include "services/sound/sound_service.hpp"

#include <algorithm>

namespace services {

SoundService::SoundService(drivers::IPiezoDriver& driver) : engine_(driver) {}

void SoundService::set_volume_percent(uint8_t percent) {
    volume_percent_ = std::clamp<uint8_t>(percent, 10, 100);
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

void SoundService::play_preview_segments(const SoundSegment* segments,
                                         uint16_t count,
                                         uint64_t now_us) {
    if (segments == nullptr || count == 0) {
        return;
    }
    const SoundPattern pattern{segments, count, SoundPriority::Preview, true};
    engine_.request(pattern, false, 100, now_us);
}

bool SoundService::play_preview_midi(const uint8_t* midi_data,
                                     size_t midi_size,
                                     uint64_t now_us) {
    if (midi_data == nullptr || midi_size == 0) {
        return false;
    }
    const SoundPattern pattern{
        nullptr,
        0,
        SoundPriority::Preview,
        true,
        true,
        true,
        midi_data,
        static_cast<uint32_t>(midi_size),
    };
    return engine_.request(pattern, false, volume_percent_, now_us);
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

}  // namespace services
