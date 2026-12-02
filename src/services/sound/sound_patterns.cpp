#include "services/sound/sound_patterns.hpp"

#include <array>

namespace services::sound_patterns {

namespace {

// Calibrated for GP14 active buzzer (~48% audible floor, 100% full DC loud).

constexpr std::array<SoundSegment, 1> kUiTickSegs = {{
    {SegmentType::Tone, 2200, 2200, 6, 0, 0, 52},
}};
constexpr SoundPattern kUiTickPattern{
    kUiTickSegs.data(), static_cast<uint8_t>(kUiTickSegs.size()), SoundPriority::Ui, false};

constexpr std::array<SoundSegment, 1> kUiNavigateSegs = {{
    {SegmentType::Tone, 2100, 2100, 8, 0, 0, 55},
}};
constexpr SoundPattern kUiNavigatePattern{
    kUiNavigateSegs.data(), static_cast<uint8_t>(kUiNavigateSegs.size()), SoundPriority::Ui, false};

constexpr std::array<SoundSegment, 3> kUiConfirmSegs = {{
    {SegmentType::Tone, 2050, 2050, 22, 0, 0, 60},
    {SegmentType::Silence, 0, 0, 18, 0, 0, 0},
    {SegmentType::Tone, 2450, 2450, 32, 0, 8, 65},
}};
constexpr SoundPattern kUiConfirmPattern{
    kUiConfirmSegs.data(), static_cast<uint8_t>(kUiConfirmSegs.size()), SoundPriority::Ui, true};

constexpr std::array<SoundSegment, 3> kUiRejectSegs = {{
    {SegmentType::Tone, 2350, 2350, 25, 0, 0, 60},
    {SegmentType::Silence, 0, 0, 20, 0, 0, 0},
    {SegmentType::Tone, 1900, 1900, 35, 0, 10, 58},
}};
constexpr SoundPattern kUiRejectPattern{
    kUiRejectSegs.data(), static_cast<uint8_t>(kUiRejectSegs.size()), SoundPriority::Ui, true};

constexpr std::array<SoundSegment, 3> kHourlyChimeSegs = {{
    {SegmentType::Tone, 2000, 2000, 55, 8, 20, 72},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 85, 8, 35, 78},
}};
constexpr SoundPattern kHourlyChimePattern{
    kHourlyChimeSegs.data(), static_cast<uint8_t>(kHourlyChimeSegs.size()), SoundPriority::Chime, true};

// 1: gentle ("Gentle Double-Beep")
constexpr std::array<SoundSegment, 4> kAlarmGentleSegs = {{
    {SegmentType::Tone, 2200, 2200, 45, 8, 12, 90},
    {SegmentType::Silence, 0, 0, 75, 0, 0, 0},
    {SegmentType::Tone, 2200, 2200, 55, 8, 15, 95},
    {SegmentType::Silence, 0, 0, 850, 0, 0, 0},
}};

// 2: classic ("Classic Quad-Pulse")
constexpr std::array<SoundSegment, 8> kAlarmClassicSegs = {{
    {SegmentType::Tone, 2400, 2400, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 650, 0, 0, 0},
}};

// 3: chime ("Rising Chirp")
constexpr std::array<SoundSegment, 4> kAlarmChimeSegs = {{
    {SegmentType::Tone, 1950, 2200, 65, 8, 12, 95},
    {SegmentType::Silence, 0, 0, 70, 0, 0, 0},
    {SegmentType::Tone, 2200, 2480, 80, 8, 18, 100},
    {SegmentType::Silence, 0, 0, 750, 0, 0, 0},
}};

// 4: urgent ("Brisk Duo-Tone")
constexpr std::array<SoundSegment, 8> kAlarmUrgentSegs = {{
    {SegmentType::Tone, 2250, 2250, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 45, 0, 0, 0},
    {SegmentType::Tone, 2500, 2500, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 45, 0, 0, 0},
    {SegmentType::Tone, 2250, 2250, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 45, 0, 0, 0},
    {SegmentType::Tone, 2500, 2500, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 450, 0, 0, 0},
}};

struct AlarmPatternEntry {
    const char* name;
    SoundPattern pattern;
};

constexpr std::array<AlarmPatternEntry, kAlarmPatternCount> kAlarmPatterns = {{
    {"gentle",
     {kAlarmGentleSegs.data(), static_cast<uint8_t>(kAlarmGentleSegs.size()), SoundPriority::Alarm, true}},
    {"classic",
     {kAlarmClassicSegs.data(), static_cast<uint8_t>(kAlarmClassicSegs.size()), SoundPriority::Alarm, true}},
    {"chime",
     {kAlarmChimeSegs.data(), static_cast<uint8_t>(kAlarmChimeSegs.size()), SoundPriority::Alarm, true}},
    {"urgent",
     {kAlarmUrgentSegs.data(), static_cast<uint8_t>(kAlarmUrgentSegs.size()), SoundPriority::Alarm, true}},
}};

uint8_t clamp_alarm_index(uint8_t index) {
    return (index < kAlarmPatternCount) ? index : 0;
}

}  // namespace

const SoundPattern& ui_tick() { return kUiTickPattern; }
const SoundPattern& ui_navigate() { return kUiNavigatePattern; }
const SoundPattern& ui_confirm() { return kUiConfirmPattern; }
const SoundPattern& ui_reject() { return kUiRejectPattern; }
const SoundPattern& hourly_chime() { return kHourlyChimePattern; }

const char* alarm_name(uint8_t index) {
    return kAlarmPatterns[clamp_alarm_index(index)].name;
}

const SoundPattern& alarm_pattern(uint8_t index) {
    return kAlarmPatterns[clamp_alarm_index(index)].pattern;
}

SoundPattern alarm_preview_pattern(uint8_t index) {
    SoundPattern preview = alarm_pattern(index);
    preview.priority = SoundPriority::Preview;
    return preview;
}

}  // namespace services::sound_patterns
