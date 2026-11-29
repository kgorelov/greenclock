#include "services/sound_service.hpp"

#include <array>

namespace services {

namespace {

// Equal-tempered note frequencies (pitched in Octave 5-7 for maximum clarity on a PCB piezo buzzer)
constexpr uint16_t kNoteG4 = 392;
constexpr uint16_t kNoteGs4 = 415;
constexpr uint16_t kNoteA4 = 440;
constexpr uint16_t kNoteBb4 = 466;
constexpr uint16_t kNoteB4 = 494;

constexpr uint16_t kNoteC5 = 523;
constexpr uint16_t kNoteCs5 = 554;
constexpr uint16_t kNoteD5 = 587;
constexpr uint16_t kNoteDs5 = 622;
constexpr uint16_t kNoteE5 = 659;
constexpr uint16_t kNoteF5 = 698;
constexpr uint16_t kNoteFs5 = 740;
constexpr uint16_t kNoteG5 = 784;
constexpr uint16_t kNoteGs5 = 831;
constexpr uint16_t kNoteA5 = 880;
constexpr uint16_t kNoteBb5 = 932;
constexpr uint16_t kNoteB5 = 988;

constexpr uint16_t kNoteC6 = 1047;
constexpr uint16_t kNoteCs6 = 1109;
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

constexpr std::array<NoteStep, 1> kClickSteps = {{
    {2000, 25, 25},
}};

constexpr std::array<NoteStep, 2> kChimeSteps = {{
    {kNoteE6, 130, 105},
    {kNoteG6, 220, 195},
}};

// -----------------------------------------------------------------------------
// 1: Pac-Man Intro Theme (Toshio Kai, 1980)
// 105 BPM: 16th = 140 ms, 32nd = 70 ms, dotted-16th = 210 ms, 8th = 280 ms.
// Pure single-voice lead in Octave 5-7 for crisp bell-like clarity.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 32> kPacmanMelody = {{
    // Bar 1 (B major)
    {kNoteB5, 140, 110},
    {kNoteB6, 140, 110},
    {kNoteFs6, 140, 110},
    {kNoteDs6, 140, 110},
    {kNoteB6, 70, 55},
    {kNoteFs6, 210, 175},
    {kNoteDs6, 280, 235},

    // Bar 2 (C major)
    {kNoteC6, 140, 110},
    {kNoteC7, 140, 110},
    {kNoteG6, 140, 110},
    {kNoteE6, 140, 110},
    {kNoteC7, 70, 55},
    {kNoteG6, 210, 175},
    {kNoteE6, 280, 235},

    // Bar 3 (B major)
    {kNoteB5, 140, 110},
    {kNoteB6, 140, 110},
    {kNoteFs6, 140, 110},
    {kNoteDs6, 140, 110},
    {kNoteB6, 70, 55},
    {kNoteFs6, 210, 175},
    {kNoteDs6, 280, 235},

    // Bar 4 (Chromatic rising turnaround)
    {kNoteDs6, 70, 58},
    {kNoteE6, 70, 58},
    {kNoteF6, 140, 110},
    {kNoteF6, 70, 58},
    {kNoteFs6, 70, 58},
    {kNoteG6, 140, 110},
    {kNoteG6, 70, 58},
    {kNoteGs6, 70, 58},
    {kNoteA6, 140, 110},
    {kNoteB6, 280, 240},
    {0, 350, 0},
}};

// -----------------------------------------------------------------------------
// 2: Tetris Theme A (Korobeiniki)
// 150 BPM: quarter = 400 ms, 8th = 200 ms, dotted-quarter = 600 ms, half = 800 ms.
// Complete 16-bar A1 + A2 + B1 + B2 sections in Octave 5-6.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 58> kTetrisMelody = {{
    // A1 (Bars 1-4)
    {kNoteE6, 400, 340},
    {kNoteB5, 200, 165},
    {kNoteC6, 200, 165},
    {kNoteD6, 400, 340},
    {kNoteC6, 200, 165},
    {kNoteB5, 200, 165},

    {kNoteA5, 400, 340},
    {kNoteA5, 200, 165},
    {kNoteC6, 200, 165},
    {kNoteE6, 400, 340},
    {kNoteD6, 200, 165},
    {kNoteC6, 200, 165},

    {kNoteB5, 600, 520},
    {kNoteC6, 200, 165},
    {kNoteD6, 400, 340},
    {kNoteE6, 400, 340},

    {kNoteC6, 400, 340},
    {kNoteA5, 400, 340},
    {kNoteA5, 400, 340},
    {0, 400, 0},

    // A2 (Bars 5-8)
    {0, 200, 0},
    {kNoteD6, 400, 340},
    {kNoteF6, 200, 165},
    {kNoteA6, 400, 340},
    {kNoteG6, 200, 165},
    {kNoteF6, 200, 165},

    {kNoteE6, 600, 520},
    {kNoteC6, 200, 165},
    {kNoteE6, 400, 340},
    {kNoteD6, 200, 165},
    {kNoteC6, 200, 165},

    {kNoteB5, 400, 340},
    {kNoteB5, 200, 165},
    {kNoteC6, 200, 165},
    {kNoteD6, 400, 340},
    {kNoteE6, 400, 340},

    {kNoteC6, 400, 340},
    {kNoteA5, 400, 340},
    {kNoteA5, 400, 340},
    {0, 400, 0},

    // B Section (Bars 9-16)
    {kNoteE5, 800, 720},
    {kNoteC5, 800, 720},
    {kNoteD5, 800, 720},
    {kNoteB4, 400, 340},
    {kNoteC5, 400, 340},
    {kNoteA4, 800, 720},
    {kNoteGs4, 800, 720},
    {kNoteB4, 400, 340},
    {0, 400, 0},

    {kNoteE5, 800, 720},
    {kNoteC5, 800, 720},
    {kNoteD5, 800, 720},
    {kNoteB4, 400, 340},
    {kNoteC5, 400, 340},
    {kNoteE5, 400, 340},
    {kNoteA5, 800, 720},
    {kNoteGs5, 800, 720},
    {0, 400, 0},
}};

// -----------------------------------------------------------------------------
// 3: Super Mario Bros. Overworld Theme (Koji Kondo, 1985)
// 190 BPM: 8th = 155 ms, quarter = 310 ms, triplet-quarter = 205 ms.
// Pure single-voice lead in Octave 5-6 for crisp staccato bounce.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 79> kMarioMelody = {{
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
    {kNoteBb5, 155, 120},
    {kNoteA5, 310, 240},

    {kNoteG5, 205, 170},
    {kNoteE6, 205, 170},
    {kNoteG6, 205, 170},
    {kNoteA6, 310, 240},
    {kNoteF6, 155, 120},
    {kNoteG6, 155, 120},
    {0, 155, 0},
    {kNoteE6, 310, 240},
    {kNoteC6, 155, 120},
    {kNoteD6, 155, 120},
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
    {kNoteBb5, 155, 120},
    {kNoteA5, 310, 240},

    {kNoteG5, 205, 170},
    {kNoteE6, 205, 170},
    {kNoteG6, 205, 170},
    {kNoteA6, 310, 240},
    {kNoteF6, 155, 120},
    {kNoteG6, 155, 120},
    {0, 155, 0},
    {kNoteE6, 310, 240},
    {kNoteC6, 155, 120},
    {kNoteD6, 155, 120},
    {kNoteB5, 310, 240},
    {0, 155, 0},

    // Phrase B (Complete 4-bar turn)
    {0, 310, 0},
    {kNoteG6, 155, 120},
    {kNoteFs6, 155, 120},
    {kNoteF6, 155, 120},
    {kNoteDs6, 310, 240},
    {kNoteE6, 155, 120},
    {0, 155, 0},
    {kNoteGs5, 155, 120},
    {kNoteA5, 155, 120},
    {kNoteC6, 155, 120},
    {0, 155, 0},
    {kNoteA5, 155, 120},
    {kNoteC6, 155, 120},
    {kNoteD6, 155, 120},

    {0, 310, 0},
    {kNoteG6, 155, 120},
    {kNoteFs6, 155, 120},
    {kNoteF6, 155, 120},
    {kNoteDs6, 310, 240},
    {kNoteE6, 155, 120},
    {0, 155, 0},
    {kNoteC7, 310, 240},
    {kNoteC7, 155, 120},
    {kNoteC7, 465, 380},
}};

// -----------------------------------------------------------------------------
// 4: Mortal Kombat Theme (Techno Syndrome - The Immortals, 1994)
// 138 BPM: 8th = 215 ms, 16th = 108 ms.
// Pure staccato synth lead in Octave 5-6 (Am -> C -> G -> F + variation B).
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 64> kMortalKombatMelody = {{
    // Section A: Bar 1 (A minor)
    {kNoteA5, 215, 165},
    {kNoteA5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteA5, 215, 165},
    {kNoteD6, 215, 165},
    {kNoteA5, 215, 165},
    {kNoteE6, 215, 165},
    {kNoteD6, 215, 165},

    // Bar 2 (C major)
    {kNoteC6, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteE6, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteG6, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteE6, 215, 165},
    {kNoteC6, 215, 165},

    // Bar 3 (G major)
    {kNoteG5, 215, 165},
    {kNoteG5, 215, 165},
    {kNoteB5, 215, 165},
    {kNoteG5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteG5, 215, 165},
    {kNoteD6, 215, 165},
    {kNoteC6, 215, 165},

    // Bar 4 (F major)
    {kNoteF5, 215, 165},
    {kNoteF5, 215, 165},
    {kNoteA5, 215, 165},
    {kNoteF5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteF5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteB5, 215, 165},

    // Section B (Melodic hook variation): Bar 5 (A minor)
    {kNoteA5, 322, 260},
    {kNoteA5, 322, 260},
    {kNoteA5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteD6, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteB5, 215, 165},

    // Bar 6 (C major)
    {kNoteC6, 322, 260},
    {kNoteC6, 322, 260},
    {kNoteC6, 215, 165},
    {kNoteE6, 215, 165},
    {kNoteG6, 215, 165},
    {kNoteE6, 215, 165},
    {kNoteD6, 215, 165},

    // Bar 7 (G major)
    {kNoteB5, 322, 260},
    {kNoteB5, 322, 260},
    {kNoteB5, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteD6, 215, 165},
    {kNoteC6, 215, 165},
    {kNoteB5, 215, 165},

    // Bar 8 (F major -> E turnaround)
    {kNoteA5, 322, 260},
    {kNoteA5, 322, 260},
    {kNoteA5, 215, 165},
    {kNoteF5, 215, 165},
    {kNoteG5, 215, 165},
    {kNoteA5, 215, 165},
    {kNoteB5, 215, 165},
    {kNoteE5, 108, 85},
    {kNoteG5, 108, 85},
    {kNoteB5, 108, 85},
    {kNoteE6, 108, 85},
}};

struct MelodyDef {
    const char* name;
    const NoteStep* steps;
    size_t count;
};

constexpr std::array<MelodyDef, SoundService::kMelodyCount> kMelodies = {{
    {"pacman", kPacmanMelody.data(), kPacmanMelody.size()},
    {"tetris", kTetrisMelody.data(), kTetrisMelody.size()},
    {"mario", kMarioMelody.data(), kMarioMelody.size()},
    {"mortalkombat", kMortalKombatMelody.data(), kMortalKombatMelody.size()},
}};

}  // namespace

SoundService::SoundService(drivers::IBuzzer& buzzer) : buzzer_(buzzer) {}

void SoundService::set_volume_percent(uint8_t percent) {
    if (percent < 10) {
        percent = 10;
    } else if (percent > 100) {
        percent = 100;
    }
    volume_percent_ = percent;
}

void SoundService::set_alarm_melody(uint8_t index) {
    alarm_melody_ = (index < kMelodyCount) ? index : 0;
}

const char* SoundService::melody_name(uint8_t index) {
    return (index < kMelodyCount) ? kMelodies[index].name : kMelodies[0].name;
}

void SoundService::play_click(uint64_t now_us) {
    if (pattern_ == SoundPattern::Alarm) {
        return;
    }
    start_sequence(SoundPattern::ButtonClick, kClickSteps.data(), kClickSteps.size(), false, now_us);
}

void SoundService::play_hourly_chime(uint64_t now_us) {
    if (pattern_ == SoundPattern::Alarm) {
        return;
    }
    start_sequence(SoundPattern::HourlyChime, kChimeSteps.data(), kChimeSteps.size(), false, now_us);
}

void SoundService::play_melody_preview(uint8_t index, uint64_t now_us) {
    if (pattern_ == SoundPattern::Alarm) {
        return;
    }
    const uint8_t safe_idx = (index < kMelodyCount) ? index : 0;
    const MelodyDef& m = kMelodies[safe_idx];
    start_sequence(SoundPattern::Preview, m.steps, m.count, false, now_us);
}

void SoundService::play_alarm(uint64_t now_us) {
    const MelodyDef& m = kMelodies[alarm_melody_];
    start_sequence(SoundPattern::Alarm, m.steps, m.count, true, now_us);
}

void SoundService::stop_alarm() {
    if (pattern_ == SoundPattern::Alarm) {
        stop_all();
    }
}

void SoundService::stop_all() {
    pattern_ = SoundPattern::None;
    steps_ = nullptr;
    step_count_ = 0;
    step_index_ = 0;
    loop_ = false;
    step_start_us_ = 0;
    next_transition_us_ = 0;
    buzzer_.stop();
}

uint16_t SoundService::effective_gate_ms(const NoteStep& step) {
    if (step.gate_ms > 0 && step.gate_ms <= step.duration_ms) {
        return step.gate_ms;
    }
    if (step.duration_ms > 40) {
        return static_cast<uint16_t>((static_cast<uint32_t>(step.duration_ms) * 4u) / 5u);
    }
    return step.duration_ms;
}

void SoundService::process(uint64_t now_us) {
    if (pattern_ == SoundPattern::None || steps_ == nullptr || step_count_ == 0) {
        return;
    }

    while (now_us >= next_transition_us_) {
        ++step_index_;
        if (step_index_ >= step_count_) {
            if (!loop_) {
                stop_all();
                return;
            }
            step_index_ = 0;
        }
        step_start_us_ = next_transition_us_;
        next_transition_us_ = step_start_us_ + static_cast<uint64_t>(steps_[step_index_].duration_ms) * 1000u;
    }

    update_voice_output(now_us);
}

void SoundService::start_sequence(SoundPattern pattern,
                                  const NoteStep* steps,
                                  size_t count,
                                  bool loop,
                                  uint64_t now_us) {
    pattern_ = pattern;
    steps_ = steps;
    step_count_ = count;
    step_index_ = 0;
    loop_ = loop;
    step_start_us_ = now_us;
    next_transition_us_ = now_us + static_cast<uint64_t>(steps[0].duration_ms) * 1000u;
    update_voice_output(now_us);
}

void SoundService::update_voice_output(uint64_t now_us) {
    const NoteStep& step = steps_[step_index_];
    if (step.freq_hz == 0) {
        buzzer_.stop();
        return;
    }

    const uint64_t elapsed_us = (now_us >= step_start_us_) ? (now_us - step_start_us_) : 0;
    const uint64_t gate_us = static_cast<uint64_t>(effective_gate_ms(step)) * 1000u;
    if (elapsed_us >= gate_us) {
        buzzer_.stop();
        return;
    }

    buzzer_.start_note(step.freq_hz, volume_percent_);
}

}  // namespace services
