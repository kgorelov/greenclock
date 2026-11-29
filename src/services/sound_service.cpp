#include "services/sound_service.hpp"

#include <array>

namespace services {

namespace {

constexpr uint16_t kNoteE4 = 330;
constexpr uint16_t kNoteF4 = 349;
constexpr uint16_t kNoteG4 = 392;
constexpr uint16_t kNoteA4 = 440;
constexpr uint16_t kNoteBb4 = 466;
constexpr uint16_t kNoteB4 = 494;
constexpr uint16_t kNoteC5 = 523;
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
    {2000, 30},
}};

constexpr std::array<NoteStep, 3> kChimeSteps = {{
    {kNoteE5, 110},
    {0, 40},
    {kNoteG5, 180},
}};

// 1: Pac-Man Theme
constexpr std::array<NoteStep, 33> kPacmanMelody = {{
    {kNoteB4, 90}, {0, 20}, {kNoteB5, 90}, {0, 20}, {kNoteFs5, 90}, {0, 20}, {kNoteDs5, 90}, {0, 20},
    {kNoteB5, 80}, {kNoteFs5, 80}, {kNoteDs5, 170}, {0, 40},
    {kNoteC5, 90}, {0, 20}, {kNoteC6, 90}, {0, 20}, {kNoteG5, 90}, {0, 20}, {kNoteE5, 90}, {0, 20},
    {kNoteC6, 80}, {kNoteG5, 80}, {kNoteE5, 170}, {0, 40},
    {kNoteB4, 90}, {0, 20}, {kNoteB5, 90}, {0, 20}, {kNoteFs5, 90}, {0, 20}, {kNoteDs5, 90}, {0, 20},
    {0, 350},
}};

// 2: Tetris Theme (Korobeiniki)
constexpr std::array<NoteStep, 22> kTetrisMelody = {{
    {kNoteE5, 240}, {kNoteB4, 120}, {kNoteC5, 120}, {kNoteD5, 240}, {kNoteC5, 120}, {kNoteB4, 120},
    {kNoteA4, 220}, {0, 20}, {kNoteA4, 120}, {kNoteC5, 120}, {kNoteE5, 240}, {kNoteD5, 120},
    {kNoteC5, 120}, {kNoteB4, 240}, {kNoteC5, 120}, {kNoteD5, 240}, {kNoteE5, 240}, {kNoteC5, 240},
    {kNoteA4, 220}, {0, 20}, {kNoteA4, 280}, {0, 350},
}};

// 3: Super Mario Bros. Overworld Theme
constexpr std::array<NoteStep, 28> kMarioMelody = {{
    {kNoteE5, 120}, {0, 20}, {kNoteE5, 120}, {0, 140}, {kNoteE5, 120}, {0, 140},
    {kNoteC5, 120}, {kNoteE5, 220}, {0, 40}, {kNoteG5, 240}, {0, 240}, {kNoteG4, 240}, {0, 240},
    {kNoteC5, 220}, {0, 100}, {kNoteG4, 220}, {0, 100}, {kNoteE4, 220}, {0, 100},
    {kNoteA4, 180}, {0, 40}, {kNoteB4, 180}, {0, 40}, {kNoteBb4, 120}, {kNoteA4, 200},
    {kNoteG4, 160}, {kNoteE5, 160}, {0, 350},
}};

// 4: Mortal Kombat Theme (Techno Syndrome)
constexpr std::array<NoteStep, 33> kMortalKombatMelody = {{
    {kNoteA4, 110}, {0, 25}, {kNoteA4, 110}, {0, 25}, {kNoteC5, 110}, {0, 25}, {kNoteA4, 110}, {0, 25},
    {kNoteD5, 110}, {0, 25}, {kNoteA4, 110}, {0, 25}, {kNoteE5, 110}, {0, 25}, {kNoteD5, 110}, {0, 25},
    {kNoteC5, 110}, {0, 25}, {kNoteC5, 110}, {0, 25}, {kNoteE5, 110}, {0, 25}, {kNoteC5, 110}, {0, 25},
    {kNoteG5, 110}, {0, 25}, {kNoteC5, 110}, {0, 25}, {kNoteE5, 110}, {0, 25}, {kNoteC5, 110}, {0, 25},
    {0, 250},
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
    next_transition_us_ = 0;
    buzzer_.stop();
}

void SoundService::process(uint64_t now_us) {
    if (pattern_ == SoundPattern::None || steps_ == nullptr || step_count_ == 0) {
        return;
    }

    if (now_us < next_transition_us_) {
        return;
    }

    ++step_index_;
    if (step_index_ >= step_count_) {
        if (!loop_) {
            stop_all();
            return;
        }
        step_index_ = 0;
    }

    next_transition_us_ = now_us + static_cast<uint64_t>(steps_[step_index_].duration_ms) * 1000u;
    apply_current_step();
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
    next_transition_us_ = now_us + static_cast<uint64_t>(steps[0].duration_ms) * 1000u;
    apply_current_step();
}

void SoundService::apply_current_step() {
    const NoteStep& step = steps_[step_index_];
    if (step.freq_hz == 0) {
        buzzer_.stop();
    } else {
        buzzer_.start_note(step.freq_hz, volume_percent_);
    }
}

}  // namespace services
