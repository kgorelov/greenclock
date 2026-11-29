#pragma once

#include <cstddef>
#include <cstdint>

#include "drivers/buzzer.hpp"

namespace services {

enum class SoundPattern : uint8_t {
    None = 0,
    ButtonClick,
    HourlyChime,
    Preview,
    Alarm,
};

struct NoteStep {
    uint16_t freq_hz;      // 0 = rest/silence
    uint16_t duration_ms;
};

/**
 * Plays non-blocking buzzer melodies and chimes using monotonic deadlines,
 * managing volume and priority between alarm alerts and UI feedback.
 */
class SoundService {
public:
    static constexpr size_t kMelodyCount = 4;

    explicit SoundService(drivers::IBuzzer& buzzer);

    void set_volume_percent(uint8_t percent);
    uint8_t volume_percent() const { return volume_percent_; }

    void set_alarm_melody(uint8_t index);
    uint8_t alarm_melody() const { return alarm_melody_; }
    static const char* melody_name(uint8_t index);

    void play_click(uint64_t now_us);
    void play_hourly_chime(uint64_t now_us);
    void play_melody_preview(uint8_t index, uint64_t now_us);
    void play_alarm(uint64_t now_us);
    void stop_alarm();
    void stop_all();

    void process(uint64_t now_us);
    SoundPattern active_pattern() const { return pattern_; }

private:
    void start_sequence(SoundPattern pattern, const NoteStep* steps, size_t count, bool loop, uint64_t now_us);
    void apply_current_step();

    drivers::IBuzzer& buzzer_;
    uint8_t volume_percent_ = 80;
    uint8_t alarm_melody_ = 0;

    SoundPattern pattern_ = SoundPattern::None;
    const NoteStep* steps_ = nullptr;
    size_t step_count_ = 0;
    size_t step_index_ = 0;
    bool loop_ = false;
    uint64_t next_transition_us_ = 0;
};

}  // namespace services
