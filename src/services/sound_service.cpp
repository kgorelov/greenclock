#include "services/sound_service.hpp"

#include <array>

namespace services {

namespace {

// Equal-tempered note frequencies (A4 = 440 Hz)
constexpr uint16_t kNoteE2 = 82;
constexpr uint16_t kNoteF2 = 87;
constexpr uint16_t kNoteFs2 = 92;
constexpr uint16_t kNoteG2 = 98;
constexpr uint16_t kNoteGs2 = 104;
constexpr uint16_t kNoteA2 = 110;
constexpr uint16_t kNoteB2 = 123;

constexpr uint16_t kNoteC3 = 131;
constexpr uint16_t kNoteCs3 = 139;
constexpr uint16_t kNoteD3 = 147;
constexpr uint16_t kNoteDs3 = 156;
constexpr uint16_t kNoteE3 = 165;
constexpr uint16_t kNoteF3 = 175;
constexpr uint16_t kNoteFs3 = 185;
constexpr uint16_t kNoteG3 = 196;
constexpr uint16_t kNoteGs3 = 208;
constexpr uint16_t kNoteA3 = 220;
constexpr uint16_t kNoteBb3 = 233;
constexpr uint16_t kNoteB3 = 247;

constexpr uint16_t kNoteC4 = 262;
constexpr uint16_t kNoteCs4 = 277;
constexpr uint16_t kNoteD4 = 294;
constexpr uint16_t kNoteDs4 = 311;
constexpr uint16_t kNoteE4 = 330;
constexpr uint16_t kNoteF4 = 349;
constexpr uint16_t kNoteFs4 = 370;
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
constexpr uint16_t kNoteB5 = 988;
constexpr uint16_t kNoteC6 = 1047;

constexpr std::array<NoteStep, 1> kClickSteps = {{
    {2000, 25, 0, 25},
}};

constexpr std::array<NoteStep, 2> kChimeSteps = {{
    {kNoteE5, 130, kNoteC4, 110},
    {kNoteG5, 220, kNoteE4, 200},
}};

// -----------------------------------------------------------------------------
// 1: Pac-Man Intro Theme (Toshio Kai, 1980)
// 105 BPM: 16th = 140 ms, 32nd = 70 ms, dotted-8th = 420 ms, 8th = 280 ms.
// Includes the iconic syncopated 32nd-note pickup and 2-voice bass harmony.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 31> kPacmanMelody = {{
    // Bar 1 (B major over B2/F#3 bass)
    {kNoteB4, 140, kNoteB2, 115},
    {kNoteB5, 140, kNoteB2, 115},
    {kNoteFs5, 140, kNoteFs3, 115},
    {kNoteDs5, 140, kNoteFs3, 115},
    {kNoteB5, 70, kNoteB2, 62},
    {kNoteFs5, 210, kNoteB2, 185},
    {kNoteDs5, 280, kNoteFs3, 245},

    // Bar 2 (C major over C3/G3 bass)
    {kNoteC5, 140, kNoteC3, 115},
    {kNoteC6, 140, kNoteC3, 115},
    {kNoteG5, 140, kNoteG3, 115},
    {kNoteE5, 140, kNoteG3, 115},
    {kNoteC6, 70, kNoteC3, 62},
    {kNoteG5, 210, kNoteC3, 185},
    {kNoteE5, 280, kNoteG3, 245},

    // Bar 3 (B major return)
    {kNoteB4, 140, kNoteB2, 115},
    {kNoteB5, 140, kNoteB2, 115},
    {kNoteFs5, 140, kNoteFs3, 115},
    {kNoteDs5, 140, kNoteFs3, 115},
    {kNoteB5, 70, kNoteB2, 62},
    {kNoteFs5, 210, kNoteB2, 185},
    {kNoteDs5, 280, kNoteFs3, 245},

    // Bar 4 (Chromatic rising turnaround + cadence chord)
    {kNoteDs5, 70, kNoteG3, 62},
    {kNoteE5, 70, kNoteG3, 62},
    {kNoteF5, 140, kNoteG3, 120},
    {kNoteF5, 70, kNoteGs3, 62},
    {kNoteFs5, 70, kNoteGs3, 62},
    {kNoteG5, 140, kNoteGs3, 120},
    {kNoteG5, 70, kNoteA3, 62},
    {kNoteGs5, 70, kNoteA3, 62},
    {kNoteA5, 140, kNoteA3, 120},
    {kNoteB5, 340, kNoteB3, 300},
}};

// -----------------------------------------------------------------------------
// 2: Tetris Theme A (Korobeiniki)
// 150 BPM: quarter = 400 ms, 8th = 200 ms, dotted-quarter = 600 ms, half = 800 ms.
// Complete 16-bar A + B sections with 2-voice bass/harmony accompaniment.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 43> kTetrisMelody = {{
    // A1 (Bars 1-4)
    {kNoteE5, 400, kNoteE3, 350},
    {kNoteB4, 200, kNoteGs3, 175},
    {kNoteC5, 200, kNoteE3, 175},
    {kNoteD5, 400, kNoteGs3, 350},
    {kNoteC5, 200, kNoteE3, 175},
    {kNoteB4, 200, kNoteGs3, 175},

    {kNoteA4, 400, kNoteA2, 350},
    {kNoteA4, 200, kNoteE3, 175},
    {kNoteC5, 200, kNoteA3, 175},
    {kNoteE5, 400, kNoteA2, 350},
    {kNoteD5, 200, kNoteE3, 175},
    {kNoteC5, 200, kNoteA3, 175},

    {kNoteB4, 600, kNoteGs3, 530},
    {kNoteC5, 200, kNoteE3, 175},
    {kNoteD5, 400, kNoteGs3, 350},
    {kNoteE5, 400, kNoteE3, 350},

    {kNoteC5, 400, kNoteA2, 350},
    {kNoteA4, 400, kNoteE3, 350},
    {kNoteA4, 400, kNoteA2, 350},
    {0, 400, 0, 0},

    // A2 (Bars 5-8: D minor -> C major -> E7 -> A minor)
    {0, 200, 0, 0},
    {kNoteD5, 400, kNoteD3, 350},
    {kNoteF5, 200, kNoteA3, 175},
    {kNoteA5, 400, kNoteD3, 350},
    {kNoteG5, 200, kNoteF3, 175},
    {kNoteF5, 200, kNoteA3, 175},

    {kNoteE5, 600, kNoteC3, 530},
    {kNoteC5, 200, kNoteG3, 175},
    {kNoteE5, 400, kNoteC3, 350},
    {kNoteD5, 200, kNoteG3, 175},
    {kNoteC5, 200, kNoteC3, 175},

    {kNoteB4, 400, kNoteE3, 350},
    {kNoteB4, 200, kNoteGs3, 175},
    {kNoteC5, 200, kNoteE3, 175},
    {kNoteD5, 400, kNoteGs3, 350},
    {kNoteE5, 400, kNoteE3, 350},

    {kNoteC5, 400, kNoteA2, 350},
    {kNoteA4, 400, kNoteE3, 350},
    {kNoteA4, 400, kNoteA2, 350},
    {0, 400, 0, 0},

    // B Section (Lyrical 2-voice harmony)
    {kNoteE4, 800, kNoteC4, 730},
    {kNoteC4, 800, kNoteA3, 730},
    {kNoteD4, 800, kNoteB3, 730},
}};

// -----------------------------------------------------------------------------
// 3: Super Mario Bros. Overworld Theme (Koji Kondo, 1985)
// 190 BPM: 8th = 155 ms, quarter = 310 ms, triplet-quarter = 205 ms.
// Exact syncopated intro + twice-played main A phrase with 2-voice harmony.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 59> kMarioMelody = {{
    // Intro (2 bars)
    {kNoteE5, 155, kNoteFs4, 125},
    {kNoteE5, 155, kNoteFs4, 125},
    {0, 155, 0, 0},
    {kNoteE5, 155, kNoteFs4, 125},
    {0, 155, 0, 0},
    {kNoteC5, 155, kNoteFs4, 125},
    {kNoteE5, 310, kNoteFs4, 260},
    {kNoteG5, 310, kNoteB4, 260},
    {0, 310, 0, 0},
    {kNoteG4, 310, kNoteG3, 260},
    {0, 310, 0, 0},

    // Main Phrase A (Pass 1)
    {kNoteC5, 310, kNoteE4, 260},
    {0, 155, 0, 0},
    {kNoteG4, 310, kNoteC4, 260},
    {0, 155, 0, 0},
    {kNoteE4, 310, kNoteG3, 260},
    {0, 155, 0, 0},
    {kNoteA4, 310, kNoteC4, 260},
    {kNoteB4, 310, kNoteD4, 260},
    {kNoteBb4, 155, kNoteCs4, 130},
    {kNoteA4, 310, kNoteC4, 260},

    // Quarter-note triplets: G4 - E5 - G5
    {kNoteG4, 205, kNoteC4, 175},
    {kNoteE5, 205, kNoteG4, 175},
    {kNoteG5, 205, kNoteB4, 175},
    {kNoteA5, 310, kNoteC5, 260},
    {kNoteF5, 155, kNoteA4, 130},
    {kNoteG5, 155, kNoteB4, 130},
    {0, 155, 0, 0},
    {kNoteE5, 310, kNoteG4, 260},
    {kNoteC5, 155, kNoteE4, 130},
    {kNoteD5, 155, kNoteF4, 130},
    {kNoteB4, 310, kNoteD4, 260},
    {0, 155, 0, 0},

    // Main Phrase A (Pass 2)
    {kNoteC5, 310, kNoteE4, 260},
    {0, 155, 0, 0},
    {kNoteG4, 310, kNoteC4, 260},
    {0, 155, 0, 0},
    {kNoteE4, 310, kNoteG3, 260},
    {0, 155, 0, 0},
    {kNoteA4, 310, kNoteC4, 260},
    {kNoteB4, 310, kNoteD4, 260},
    {kNoteBb4, 155, kNoteCs4, 130},
    {kNoteA4, 310, kNoteC4, 260},

    {kNoteG4, 205, kNoteC4, 175},
    {kNoteE5, 205, kNoteG4, 175},
    {kNoteG5, 205, kNoteB4, 175},
    {kNoteA5, 310, kNoteC5, 260},
    {kNoteF5, 155, kNoteA4, 130},
    {kNoteG5, 155, kNoteB4, 130},
    {0, 155, 0, 0},
    {kNoteE5, 310, kNoteG4, 260},
    {kNoteC5, 155, kNoteE4, 130},
    {kNoteD5, 155, kNoteF4, 130},
    {kNoteB4, 310, kNoteD4, 260},
    {0, 310, 0, 0},

    // B Phrase hook
    {kNoteG5, 155, kNoteE5, 130},
    {kNoteFs5, 155, kNoteDs5, 130},
    {kNoteF5, 155, kNoteD5, 130},
    {kNoteDs5, 310, kNoteC5, 260},
}};

// -----------------------------------------------------------------------------
// 4: Mortal Kombat Theme (Techno Syndrome - The Immortals, 1994)
// 138 BPM: 8th = 215 ms, 16th = 107 ms.
// Complete 4-chord cycle (Am - C - G - F) played twice with bass + high lead.
// -----------------------------------------------------------------------------
constexpr std::array<NoteStep, 64> kMortalKombatMelody = {{
    // Pass 1: Bar 1 (A minor)
    {kNoteA4, 215, kNoteA2, 175},
    {kNoteA4, 215, kNoteA2, 175},
    {kNoteC5, 215, kNoteA2, 175},
    {kNoteA4, 215, kNoteA2, 175},
    {kNoteD5, 215, kNoteA2, 175},
    {kNoteA4, 215, kNoteA2, 175},
    {kNoteE5, 215, kNoteA2, 175},
    {kNoteD5, 215, kNoteA2, 175},

    // Bar 2 (C major)
    {kNoteC5, 215, kNoteC3, 175},
    {kNoteC5, 215, kNoteC3, 175},
    {kNoteE5, 215, kNoteC3, 175},
    {kNoteC5, 215, kNoteC3, 175},
    {kNoteG5, 215, kNoteC3, 175},
    {kNoteC5, 215, kNoteC3, 175},
    {kNoteE5, 215, kNoteC3, 175},
    {kNoteC5, 215, kNoteC3, 175},

    // Bar 3 (G major)
    {kNoteG4, 215, kNoteG2, 175},
    {kNoteG4, 215, kNoteG2, 175},
    {kNoteB4, 215, kNoteG2, 175},
    {kNoteG4, 215, kNoteG2, 175},
    {kNoteC5, 215, kNoteG2, 175},
    {kNoteG4, 215, kNoteG2, 175},
    {kNoteD5, 215, kNoteG2, 175},
    {kNoteC5, 215, kNoteG2, 175},

    // Bar 4 (F major)
    {kNoteF4, 215, kNoteF2, 175},
    {kNoteF4, 215, kNoteF2, 175},
    {kNoteA4, 215, kNoteF2, 175},
    {kNoteF4, 215, kNoteF2, 175},
    {kNoteC5, 215, kNoteF2, 175},
    {kNoteF4, 215, kNoteF2, 175},
    {kNoteC5, 215, kNoteF2, 175},
    {kNoteB4, 215, kNoteE2, 175},

    // Pass 2 (with upper octave harmony energy): Bar 5 (A minor)
    {kNoteA4, 215, kNoteA3, 175},
    {kNoteA4, 215, kNoteA3, 175},
    {kNoteC5, 215, kNoteA3, 175},
    {kNoteA4, 215, kNoteA3, 175},
    {kNoteD5, 215, kNoteA3, 175},
    {kNoteA4, 215, kNoteA3, 175},
    {kNoteE5, 215, kNoteA3, 175},
    {kNoteD5, 215, kNoteA3, 175},

    // Bar 6 (C major)
    {kNoteC5, 215, kNoteC4, 175},
    {kNoteC5, 215, kNoteC4, 175},
    {kNoteE5, 215, kNoteC4, 175},
    {kNoteC5, 215, kNoteC4, 175},
    {kNoteG5, 215, kNoteC4, 175},
    {kNoteC5, 215, kNoteC4, 175},
    {kNoteE5, 215, kNoteC4, 175},
    {kNoteC5, 215, kNoteC4, 175},

    // Bar 7 (G major)
    {kNoteG4, 215, kNoteG3, 175},
    {kNoteG4, 215, kNoteG3, 175},
    {kNoteB4, 215, kNoteG3, 175},
    {kNoteG4, 215, kNoteG3, 175},
    {kNoteC5, 215, kNoteG3, 175},
    {kNoteG4, 215, kNoteG3, 175},
    {kNoteD5, 215, kNoteG3, 175},
    {kNoteC5, 215, kNoteG3, 175},

    // Bar 8 (F major -> E turnaround)
    {kNoteF4, 215, kNoteF3, 175},
    {kNoteF4, 215, kNoteF3, 175},
    {kNoteA4, 215, kNoteF3, 175},
    {kNoteF4, 215, kNoteF3, 175},
    {kNoteC5, 215, kNoteF3, 175},
    {kNoteF4, 215, kNoteF3, 175},
    {kNoteC5, 215, kNoteE3, 175},
    {kNoteB4, 215, kNoteE3, 175},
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
        return static_cast<uint16_t>((static_cast<uint32_t>(step.duration_ms) * 7u) / 8u);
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

    uint16_t active_freq = step.freq_hz;
    if (step.freq2_hz > 0) {
        const uint64_t slice = elapsed_us / kArpeggioSliceUs;
        // Favor lead voice 2:1 over bass/harmony voice so the melody line stays prominent.
        active_freq = ((slice % 3u) == 2u) ? step.freq2_hz : step.freq_hz;
    }
    buzzer_.start_note(active_freq, volume_percent_);
}

}  // namespace services
