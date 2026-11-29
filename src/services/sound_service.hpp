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
    uint16_t freq_hz;       // Primary lead voice (0 = rest/silence)
    uint16_t duration_ms;   // Total step duration in milliseconds
    uint16_t freq2_hz = 0;  // Optional 2nd voice (bass/harmony, arpeggiated when > 0)
    uint16_t gate_ms = 0;   // Optional active tone time (< duration_ms leaves an articulation gap)
};

/**
 * Plays non-blocking 2-voice chiptune melodies and chimes using drift-free
 * monotonic deadlines, note articulation gating, and fast 2-voice arpeggiation.
 */
class SoundService {
public:
    static constexpr size_t kMelodyCount = 4;
    static constexpr uint64_t kArpeggioSliceUs = 16'000;  // ~62.5 Hz 2-voice arpeggiation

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
    void update_voice_output(uint64_t now_us);
    static uint16_t effective_gate_ms(const NoteStep& step);

    drivers::IBuzzer& buzzer_;
    uint8_t volume_percent_ = 80;
    uint8_t alarm_melody_ = 0;

    SoundPattern pattern_ = SoundPattern::None;
    const NoteStep* steps_ = nullptr;
    size_t step_count_ = 0;
    size_t step_index_ = 0;
    bool loop_ = false;
    uint64_t step_start_us_ = 0;
    uint64_t next_transition_us_ = 0;
};

}  // namespace services
