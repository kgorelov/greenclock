#pragma once

#include <cstddef>
#include <cstdint>

#include "services/sound/sound_types.hpp"

namespace services::sound_patterns {

inline constexpr size_t kAlarmPatternCount = 8;

const SoundPattern& ui_tick();
const SoundPattern& ui_navigate();
const SoundPattern& ui_confirm();
const SoundPattern& ui_reject();
const SoundPattern& volume_sample();
const SoundPattern& hourly_chime();

const char* alarm_name(uint8_t index);
const SoundPattern& alarm_pattern(uint8_t index);
SoundPattern alarm_preview_pattern(uint8_t index);

}  // namespace services::sound_patterns
