#pragma once

#include <cstdint>

#include "drivers/buzzer.hpp"

namespace services {

enum class SoundPattern : uint8_t {
    None = 0,
    ButtonClick,
    Alarm,
};

/**
 * Plays non-blocking buzzer patterns using monotonic timestamps and manages
 * priority between alarm alerts and button feedback clicks.
 */
class SoundService {
public:
    explicit SoundService(drivers::IBuzzer& buzzer);

    void play_click(uint64_t now_us);
    void play_alarm(uint64_t now_us);
    void stop_alarm();
    void stop_all();

    void process(uint64_t now_us);
    SoundPattern active_pattern() const { return pattern_; }

private:
    drivers::IBuzzer& buzzer_;
    SoundPattern pattern_ = SoundPattern::None;
    uint8_t step_index_ = 0;
    uint64_t next_transition_us_ = 0;
};

}  // namespace services
