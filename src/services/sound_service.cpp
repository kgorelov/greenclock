#include "services/sound_service.hpp"

#include <array>

namespace services {

namespace {

constexpr uint64_t kClickDurationUs = 35'000;

struct PatternStep {
    bool on;
    uint64_t duration_us;
};

constexpr std::array<PatternStep, 4> kAlarmPattern = {{
    {true, 150'000},
    {false, 100'000},
    {true, 150'000},
    {false, 600'000},
}};

}  // namespace

SoundService::SoundService(drivers::IBuzzer& buzzer) : buzzer_(buzzer) {}

void SoundService::play_click(uint64_t now_us) {
    // Do not interrupt an active alarm with button feedback.
    if (pattern_ == SoundPattern::Alarm) {
        return;
    }
    pattern_ = SoundPattern::ButtonClick;
    step_index_ = 0;
    next_transition_us_ = now_us + kClickDurationUs;
    buzzer_.start();
}

void SoundService::play_alarm(uint64_t now_us) {
    pattern_ = SoundPattern::Alarm;
    step_index_ = 0;
    next_transition_us_ = now_us + kAlarmPattern[0].duration_us;
    buzzer_.start();
}

void SoundService::stop_alarm() {
    if (pattern_ == SoundPattern::Alarm) {
        stop_all();
    }
}

void SoundService::stop_all() {
    pattern_ = SoundPattern::None;
    step_index_ = 0;
    next_transition_us_ = 0;
    buzzer_.stop();
}

void SoundService::process(uint64_t now_us) {
    if (pattern_ == SoundPattern::None) {
        return;
    }

    if (now_us < next_transition_us_) {
        return;
    }

    if (pattern_ == SoundPattern::ButtonClick) {
        stop_all();
        return;
    }

    if (pattern_ == SoundPattern::Alarm) {
        step_index_ = static_cast<uint8_t>((step_index_ + 1) % kAlarmPattern.size());
        const PatternStep& step = kAlarmPattern[step_index_];
        next_transition_us_ = now_us + step.duration_us;
        if (step.on) {
            buzzer_.start();
        } else {
            buzzer_.stop();
        }
    }
}

}  // namespace services
