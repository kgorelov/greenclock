#include "services/sound/sound_patterns.hpp"

#include <array>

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
// Pitch-Compensated Chiptune Melodies (Slots 5..8)
// -----------------------------------------------------------------------------

constexpr uint16_t kNoteE5 = 659;
constexpr uint16_t kNoteF5 = 698;
constexpr uint16_t kNoteG5 = 784;
constexpr uint16_t kNoteGs5 = 831;
constexpr uint16_t kNoteA5 = 880;
constexpr uint16_t kNoteBb5 = 932;
constexpr uint16_t kNoteB5 = 988;

constexpr uint16_t kNoteC6 = 1047;
constexpr uint16_t kNoteD6 = 1175;
constexpr uint16_t kNoteDs6 = 1245;
constexpr uint16_t kNoteE6 = 1319;
constexpr uint16_t kNoteF6 = 1397;
constexpr uint16_t kNoteFs6 = 1480;
constexpr uint16_t kNoteG6 = 1568;
constexpr uint16_t kNoteGs6 = 1661;
constexpr uint16_t kNoteA6 = 1760;
constexpr uint16_t kNoteB6 = 1976;
constexpr uint16_t kNoteC7 = 2093;

struct MelodyNote {
    uint16_t freq_hz;
    uint16_t duration_ms;
    uint16_t gate_ms;
};

// Compensate for the board's high-frequency roll-off while keeping duty in a warm,
// harmonic-rich range (~66..92%) so melodies never sound harsh or overdriven.
constexpr uint8_t compensated_note_duty(uint16_t freq_hz) {
    if (freq_hz >= 1850) {
        return 92;
    }
    if (freq_hz >= 1500) {
        return 85;
    }
    if (freq_hz >= 1150) {
        return 78;
    }
    if (freq_hz >= 850) {
        return 72;
    }
    return 66;
}

template <size_t MaxSegments>
struct CompiledMelody {
    std::array<SoundSegment, MaxSegments> segments{};
    uint16_t count = 0;
};

template <size_t NoteCount, size_t MaxSegments = NoteCount * 2>
constexpr CompiledMelody<MaxSegments> compile_melody(const std::array<MelodyNote, NoteCount>& notes) {
    CompiledMelody<MaxSegments> out{};
    uint16_t idx = 0;
    for (size_t i = 0; i < NoteCount; ++i) {
        const MelodyNote& n = notes[i];
        if (n.duration_ms == 0) {
            continue;
        }
        if (n.freq_hz == 0) {
            if (idx > 0 && out.segments[idx - 1].type == SegmentType::Silence) {
                out.segments[idx - 1].duration_ms =
                    static_cast<uint16_t>(out.segments[idx - 1].duration_ms + n.duration_ms);
            } else {
                out.segments[idx++] = {SegmentType::Silence, 0, 0, n.duration_ms, 0, 0, 0};
            }
            continue;
        }

        const uint16_t on_ms = (n.gate_ms > 0 && n.gate_ms <= n.duration_ms) ? n.gate_ms : n.duration_ms;
        const uint16_t off_ms = static_cast<uint16_t>(n.duration_ms - on_ms);
        const uint16_t atk_ms = (on_ms >= 100) ? 14 : ((on_ms >= 50) ? 8 : 4);
        const uint16_t rel_ms = (on_ms >= 220) ? 45 : ((on_ms >= 100) ? 28 : static_cast<uint16_t>(on_ms / 3u));
        out.segments[idx++] = {
            SegmentType::Tone, n.freq_hz, n.freq_hz, on_ms, atk_ms, rel_ms, compensated_note_duty(n.freq_hz)};
        if (off_ms > 0) {
            out.segments[idx++] = {SegmentType::Silence, 0, 0, off_ms, 0, 0, 0};
        }
    }
    out.count = idx;
    return out;
}

// 5: pacman — Pac-Man Intro Theme (Toshio Kai, 1980)
// 100 BPM: 16th = 150 ms, 32nd = 75 ms, dotted-16th = 225 ms, 8th = 300 ms + loop rest.
constexpr std::array<MelodyNote, 32> kPacmanNotes = {{
    // Bar 1 (B major)
    {kNoteB5, 150, 115},
    {kNoteB6, 150, 115},
    {kNoteFs6, 150, 115},
    {kNoteDs6, 150, 115},
    {kNoteB6, 75, 50},
    {kNoteFs6, 225, 180},
    {kNoteDs6, 300, 245},

    // Bar 2 (C major)
    {kNoteC6, 150, 115},
    {kNoteC7, 150, 115},
    {kNoteG6, 150, 115},
    {kNoteE6, 150, 115},
    {kNoteC7, 75, 50},
    {kNoteG6, 225, 180},
    {kNoteE6, 300, 245},

    // Bar 3 (B major)
    {kNoteB5, 150, 115},
    {kNoteB6, 150, 115},
    {kNoteFs6, 150, 115},
    {kNoteDs6, 150, 115},
    {kNoteB6, 75, 50},
    {kNoteFs6, 225, 180},
    {kNoteDs6, 300, 245},

    // Bar 4 (Chromatic rising turnaround + clean breathing rest)
    {kNoteDs6, 75, 52},
    {kNoteE6, 75, 52},
    {kNoteF6, 150, 115},
    {kNoteF6, 75, 52},
    {kNoteFs6, 75, 52},
    {kNoteG6, 150, 115},
    {kNoteG6, 75, 52},
    {kNoteGs6, 75, 52},
    {kNoteA6, 150, 115},
    {kNoteB6, 300, 250},
    {0, 650, 0},
}};
constexpr auto kPacmanCompiled = compile_melody(kPacmanNotes);

// 6: tetris — Tetris Theme A (Korobeiniki)
// 150 BPM: quarter = 400 ms, 8th = 200 ms, dotted-quarter = 600 ms, half = 800 ms.
// B-section kept in true Octave 5-6 register (G#5..A6) for balanced piezo clarity.
constexpr std::array<MelodyNote, 58> kTetrisNotes = {{
    // A1 (Bars 1-4)
    {kNoteE6, 400, 340},
    {kNoteB5, 200, 160},
    {kNoteC6, 200, 160},
    {kNoteD6, 400, 340},
    {kNoteC6, 200, 160},
    {kNoteB5, 200, 160},

    {kNoteA5, 400, 340},
    {kNoteA5, 200, 160},
    {kNoteC6, 200, 160},
    {kNoteE6, 400, 340},
    {kNoteD6, 200, 160},
    {kNoteC6, 200, 160},

    {kNoteB5, 600, 520},
    {kNoteC6, 200, 160},
    {kNoteD6, 400, 340},
    {kNoteE6, 400, 340},

    {kNoteC6, 400, 340},
    {kNoteA5, 400, 340},
    {kNoteA5, 400, 340},
    {0, 400, 0},

    // A2 (Bars 5-8)
    {0, 200, 0},
    {kNoteD6, 400, 340},
    {kNoteF6, 200, 160},
    {kNoteA6, 400, 340},
    {kNoteG6, 200, 160},
    {kNoteF6, 200, 160},

    {kNoteE6, 600, 520},
    {kNoteC6, 200, 160},
    {kNoteE6, 400, 340},
    {kNoteD6, 200, 160},
    {kNoteC6, 200, 160},

    {kNoteB5, 400, 340},
    {kNoteB5, 200, 160},
    {kNoteC6, 200, 160},
    {kNoteD6, 400, 340},
    {kNoteE6, 400, 340},

    {kNoteC6, 400, 340},
    {kNoteA5, 400, 340},
    {kNoteA5, 400, 340},
    {0, 400, 0},

    // B Section (Bars 9-16 in true E6..A6/G#5 register + loop rest)
    {kNoteE6, 800, 710},
    {kNoteC6, 800, 710},
    {kNoteD6, 800, 710},
    {kNoteB5, 400, 340},
    {kNoteC6, 400, 340},
    {kNoteA5, 800, 710},
    {kNoteGs5, 800, 710},
    {kNoteB5, 400, 340},
    {0, 400, 0},

    {kNoteE6, 800, 710},
    {kNoteC6, 800, 710},
    {kNoteD6, 800, 710},
    {kNoteB5, 400, 340},
    {kNoteC6, 400, 340},
    {kNoteE6, 400, 340},
    {kNoteA6, 800, 710},
    {kNoteGs6, 800, 710},
    {0, 650, 0},
}};
constexpr auto kTetrisCompiled = compile_melody(kTetrisNotes);

// 7: mario — Super Mario Bros. Overworld Theme (Koji Kondo, 1985)
// 190 BPM: 8th = 155 ms, quarter = 310 ms, triplet-quarter = 205 ms + loop rest.
constexpr std::array<MelodyNote, 80> kMarioNotes = {{
    // Intro (2 bars)
    {kNoteE6, 155, 115},
    {kNoteE6, 155, 115},
    {0, 155, 0},
    {kNoteE6, 155, 115},
    {0, 155, 0},
    {kNoteC6, 155, 115},
    {kNoteE6, 310, 240},
    {kNoteG6, 310, 240},
    {0, 310, 0},
    {kNoteG5, 310, 240},
    {0, 310, 0},

    // Main Phrase A (Pass 1)
    {kNoteC6, 310, 240},
    {0, 155, 0},
    {kNoteG5, 310, 240},
    {0, 155, 0},
    {kNoteE5, 310, 240},
    {0, 155, 0},
    {kNoteA5, 310, 240},
    {kNoteB5, 310, 240},
    {kNoteBb5, 155, 118},
    {kNoteA5, 310, 240},

    {kNoteG5, 205, 165},
    {kNoteE6, 205, 165},
    {kNoteG6, 205, 165},
    {kNoteA6, 310, 240},
    {kNoteF6, 155, 118},
    {kNoteG6, 155, 118},
    {0, 155, 0},
    {kNoteE6, 310, 240},
    {kNoteC6, 155, 118},
    {kNoteD6, 155, 118},
    {kNoteB5, 310, 240},
    {0, 155, 0},

    // Main Phrase A (Pass 2)
    {kNoteC6, 310, 240},
    {0, 155, 0},
    {kNoteG5, 310, 240},
    {0, 155, 0},
    {kNoteE5, 310, 240},
    {0, 155, 0},
    {kNoteA5, 310, 240},
    {kNoteB5, 310, 240},
    {kNoteBb5, 155, 118},
    {kNoteA5, 310, 240},

    {kNoteG5, 205, 165},
    {kNoteE6, 205, 165},
    {kNoteG6, 205, 165},
    {kNoteA6, 310, 240},
    {kNoteF6, 155, 118},
    {kNoteG6, 155, 118},
    {0, 155, 0},
    {kNoteE6, 310, 240},
    {kNoteC6, 155, 118},
    {kNoteD6, 155, 118},
    {kNoteB5, 310, 240},
    {0, 155, 0},

    // Phrase B (4-bar turn + clean loop rest)
    {0, 310, 0},
    {kNoteG6, 155, 118},
    {kNoteFs6, 155, 118},
    {kNoteF6, 155, 118},
    {kNoteDs6, 310, 240},
    {kNoteE6, 155, 118},
    {0, 155, 0},
    {kNoteGs5, 155, 118},
    {kNoteA5, 155, 118},
    {kNoteC6, 155, 118},
    {0, 155, 0},
    {kNoteA5, 155, 118},
    {kNoteC6, 155, 118},
    {kNoteD6, 155, 118},

    {0, 310, 0},
    {kNoteG6, 155, 118},
    {kNoteFs6, 155, 118},
    {kNoteF6, 155, 118},
    {kNoteDs6, 310, 240},
    {kNoteE6, 155, 118},
    {0, 155, 0},
    {kNoteC7, 310, 240},
    {kNoteC7, 155, 118},
    {kNoteC7, 465, 380},
    {0, 700, 0},
}};
constexpr auto kMarioCompiled = compile_melody(kMarioNotes);

// 8: mortalkombat — Mortal Kombat Theme (Techno Syndrome, 1994)
// 139 BPM: 8th = 216 ms, dotted-8th = 324 ms, 16th = 108 ms (exact 1728 ms 4/4 bars) + loop rest.
constexpr std::array<MelodyNote, 63> kMortalKombatNotes = {{
    // Section A: Bar 1 (A minor)
    {kNoteA5, 216, 165},
    {kNoteA5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteA5, 216, 165},
    {kNoteD6, 216, 165},
    {kNoteA5, 216, 165},
    {kNoteE6, 216, 165},
    {kNoteD6, 216, 165},

    // Bar 2 (C major)
    {kNoteC6, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteE6, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteG6, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteE6, 216, 165},
    {kNoteC6, 216, 165},

    // Bar 3 (G major)
    {kNoteG5, 216, 165},
    {kNoteG5, 216, 165},
    {kNoteB5, 216, 165},
    {kNoteG5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteG5, 216, 165},
    {kNoteD6, 216, 165},
    {kNoteC6, 216, 165},

    // Bar 4 (F major)
    {kNoteF5, 216, 165},
    {kNoteF5, 216, 165},
    {kNoteA5, 216, 165},
    {kNoteF5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteF5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteB5, 216, 165},

    // Section B: Bar 5 (A minor: 324+324+5*216 = 1728 ms)
    {kNoteA5, 324, 260},
    {kNoteA5, 324, 260},
    {kNoteA5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteD6, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteB5, 216, 165},

    // Bar 6 (C major)
    {kNoteC6, 324, 260},
    {kNoteC6, 324, 260},
    {kNoteC6, 216, 165},
    {kNoteE6, 216, 165},
    {kNoteG6, 216, 165},
    {kNoteE6, 216, 165},
    {kNoteD6, 216, 165},

    // Bar 7 (G major)
    {kNoteB5, 324, 260},
    {kNoteB5, 324, 260},
    {kNoteB5, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteD6, 216, 165},
    {kNoteC6, 216, 165},
    {kNoteB5, 216, 165},

    // Bar 8 (F major -> exact 4/4 E-minor 16th turnaround: 324+324+3*216+4*108 = 1728 ms)
    {kNoteA5, 324, 260},
    {kNoteA5, 324, 260},
    {kNoteA5, 216, 165},
    {kNoteF5, 216, 165},
    {kNoteG5, 216, 165},
    {kNoteE5, 108, 78},
    {kNoteG5, 108, 78},
    {kNoteB5, 108, 78},
    {kNoteE6, 108, 78},
    {0, 648, 0},
}};
constexpr auto kMortalKombatCompiled = compile_melody(kMortalKombatNotes);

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
     {kPacmanCompiled.segments.data(), kPacmanCompiled.count, SoundPriority::Alarm, true, true, true}},
    {"tetris",
     {kTetrisCompiled.segments.data(), kTetrisCompiled.count, SoundPriority::Alarm, true, true, true}},
    {"mario",
     {kMarioCompiled.segments.data(), kMarioCompiled.count, SoundPriority::Alarm, true, true, true}},
    {"mortalkombat",
     {kMortalKombatCompiled.segments.data(), kMortalKombatCompiled.count, SoundPriority::Alarm, true, true, true}},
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
