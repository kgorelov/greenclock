#include "services/sound/sound_patterns.hpp"

#include <array>

#include "services/sound/midi_patterns.hpp"

namespace services::sound_patterns {

namespace {

// -----------------------------------------------------------------------------
// Hardware-characterised acoustic parameters for Waveshare Pico-Clock-Green:
// - GP14 drives an active piezo transducer with audible PWM range >= ~48% duty
//   and full output at 100% DC duty.
// - Lower frequencies (~800..1600 Hz) sound fuller; higher frequencies
//   (> 1800 Hz) roll off in loudness and benefit from higher duty compensation.
// - 20..45 ms bursts with >= 30..40 ms silence gaps produce crisp separation.
// -----------------------------------------------------------------------------

// Subtle key & menu reaction sounds (52..62% nominal duty)
constexpr std::array<SoundSegment, 1> kUiTickSegs = {{
    {SegmentType::Tone, 2400, 2400, 15, 0, 0, 52},
}};
constexpr SoundPattern kUiTickPattern{
    kUiTickSegs.data(), static_cast<uint16_t>(kUiTickSegs.size()), SoundPriority::Ui, false};

constexpr std::array<SoundSegment, 1> kUiNavigateSegs = {{
    {SegmentType::Tone, 2250, 2250, 20, 0, 0, 54},
}};
constexpr SoundPattern kUiNavigatePattern{
    kUiNavigateSegs.data(), static_cast<uint16_t>(kUiNavigateSegs.size()), SoundPriority::Ui, false};

constexpr std::array<SoundSegment, 3> kUiConfirmSegs = {{
    {SegmentType::Tone, 2100, 2100, 25, 0, 0, 56},
    {SegmentType::Silence, 0, 0, 35, 0, 0, 0},
    {SegmentType::Tone, 2450, 2450, 40, 0, 10, 62},
}};
constexpr SoundPattern kUiConfirmPattern{
    kUiConfirmSegs.data(), static_cast<uint16_t>(kUiConfirmSegs.size()), SoundPriority::Ui, true};

constexpr std::array<SoundSegment, 3> kUiRejectSegs = {{
    {SegmentType::Tone, 2400, 2400, 28, 0, 0, 58},
    {SegmentType::Silence, 0, 0, 35, 0, 0, 0},
    {SegmentType::Tone, 1950, 1950, 42, 0, 12, 54},
}};
constexpr SoundPattern kUiRejectPattern{
    kUiRejectSegs.data(), static_cast<uint16_t>(kUiRejectSegs.size()), SoundPriority::Ui, true};

// Volume preview sample (100% nominal duty so V 10..V 100 previews full alarm range)
constexpr std::array<SoundSegment, 3> kVolumeSampleSegs = {{
    {SegmentType::Tone, 2200, 2200, 30, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 40, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 40, 4, 8, 100},
}};
constexpr SoundPattern kVolumeSamplePattern{
    kVolumeSampleSegs.data(), static_cast<uint16_t>(kVolumeSampleSegs.size()), SoundPriority::Preview, true};

// Hourly Chime
constexpr std::array<SoundSegment, 3> kHourlyChimeSegs = {{
    {SegmentType::Tone, 2000, 2000, 55, 8, 20, 72},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 85, 8, 35, 78},
}};
constexpr SoundPattern kHourlyChimePattern{
    kHourlyChimeSegs.data(),
    static_cast<uint16_t>(kHourlyChimeSegs.size()),
    SoundPriority::Chime,
    true,
    true,
    true,
};

// -----------------------------------------------------------------------------
// Classic Clock Alarms (Slots 1..4)
// -----------------------------------------------------------------------------

// 1: gentle ("Gentle Double-Beep")
constexpr std::array<SoundSegment, 4> kAlarmGentleSegs = {{
    {SegmentType::Tone, 2100, 2100, 45, 8, 12, 88},
    {SegmentType::Silence, 0, 0, 75, 0, 0, 0},
    {SegmentType::Tone, 2100, 2100, 60, 8, 15, 92},
    {SegmentType::Silence, 0, 0, 820, 0, 0, 0},
}};

// 2: classic ("Classic Quad-Pulse")
constexpr std::array<SoundSegment, 8> kAlarmClassicSegs = {{
    {SegmentType::Tone, 2350, 2350, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2350, 2350, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2350, 2350, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 65, 0, 0, 0},
    {SegmentType::Tone, 2350, 2350, 55, 5, 8, 100},
    {SegmentType::Silence, 0, 0, 650, 0, 0, 0},
}};

// 3: chime ("Rising Chirp")
constexpr std::array<SoundSegment, 4> kAlarmChimeSegs = {{
    {SegmentType::Tone, 1900, 2180, 65, 8, 12, 95},
    {SegmentType::Silence, 0, 0, 70, 0, 0, 0},
    {SegmentType::Tone, 2180, 2450, 85, 8, 18, 100},
    {SegmentType::Silence, 0, 0, 730, 0, 0, 0},
}};

// 4: urgent ("Brisk Duo-Tone")
constexpr std::array<SoundSegment, 8> kAlarmUrgentSegs = {{
    {SegmentType::Tone, 2000, 2000, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 50, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 50, 0, 0, 0},
    {SegmentType::Tone, 2000, 2000, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 50, 0, 0, 0},
    {SegmentType::Tone, 2400, 2400, 70, 4, 6, 100},
    {SegmentType::Silence, 0, 0, 460, 0, 0, 0},
}};

// -----------------------------------------------------------------------------
// Multi-Track MIDI Chiptune Melodies (Slots 5..8)
// -----------------------------------------------------------------------------

struct AlarmPatternEntry {
    const char* name;
    SoundPattern pattern;
};

constexpr std::array<AlarmPatternEntry, kAlarmPatternCount> kAlarmPatterns = {{
    {"gentle",
     {kAlarmGentleSegs.data(), static_cast<uint16_t>(kAlarmGentleSegs.size()), SoundPriority::Alarm, true, false, true}},
    {"classic",
     {kAlarmClassicSegs.data(), static_cast<uint16_t>(kAlarmClassicSegs.size()), SoundPriority::Alarm, true, false, false}},
    {"chime",
     {kAlarmChimeSegs.data(), static_cast<uint16_t>(kAlarmChimeSegs.size()), SoundPriority::Alarm, true, true, true}},
    {"urgent",
     {kAlarmUrgentSegs.data(), static_cast<uint16_t>(kAlarmUrgentSegs.size()), SoundPriority::Alarm, true, false, false}},
    {"pacman",
     {nullptr, 0, SoundPriority::Alarm, true, true, true, kPacmanMidi.data(), static_cast<uint32_t>(kPacmanMidi.size())}},
    {"tetris",
     {nullptr, 0, SoundPriority::Alarm, true, true, true, kTetrisMidi.data(), static_cast<uint32_t>(kTetrisMidi.size())}},
    {"mario",
     {nullptr, 0, SoundPriority::Alarm, true, true, true, kMarioMidi.data(), static_cast<uint32_t>(kMarioMidi.size())}},
    {"mortalkombat",
     {nullptr, 0, SoundPriority::Alarm, true, true, true, kMortalKombatMidi.data(), static_cast<uint32_t>(kMortalKombatMidi.size())}},
}};

uint8_t clamp_alarm_index(uint8_t index) {
    return (index < kAlarmPatternCount) ? index : 0;
}

}  // namespace

const SoundPattern& ui_tick() { return kUiTickPattern; }
const SoundPattern& ui_navigate() { return kUiNavigatePattern; }
const SoundPattern& ui_confirm() { return kUiConfirmPattern; }
const SoundPattern& ui_reject() { return kUiRejectPattern; }
const SoundPattern& volume_sample() { return kVolumeSamplePattern; }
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
