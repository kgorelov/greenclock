#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "drivers/pwm_piezo_driver.hpp"
#include "services/sound/sound_engine.hpp"
#include "services/sound/sound_patterns.hpp"
#include "services/sound/sound_types.hpp"

namespace services {

class SoundService {
public:
    static constexpr size_t kAlarmPatternCount = sound_patterns::kAlarmPatternCount;
    static constexpr size_t kMelodyCount = kAlarmPatternCount;

    explicit SoundService(drivers::IPiezoDriver& driver);

    // Settings
    void set_volume_percent(uint8_t percent);      // 10..100
    uint8_t volume_percent() const { return volume_percent_; }
    void set_alarm_melody(uint8_t index);          // 0..3
    uint8_t alarm_melody() const { return alarm_melody_; }
    static const char* melody_name(uint8_t index); // "gentle", "classic", "chime", "urgent"

    void set_ui_muted(bool muted) { ui_muted_ = muted; }
    bool ui_muted() const { return ui_muted_; }

    // Semantic UI feedback
    void play_ui_tick(uint64_t now_us);
    void play_ui_navigate(uint64_t now_us);
    void play_ui_confirm(uint64_t now_us);
    void play_ui_reject(uint64_t now_us);
    void play_click(uint64_t now_us) { play_ui_tick(now_us); }

    // System & Alarm sounds
    void play_volume_sample(uint64_t now_us);
    void play_hourly_chime(uint64_t now_us);
    void play_melody_preview(uint8_t index, uint64_t now_us);
    void play_alarm(uint64_t now_us);
    void stop_alarm();
    void stop_all();

    // Hardware characterisation & diagnostic hooks (Preview priority, 100% scale)
    void diag_dc(uint16_t duration_ms, uint64_t now_us);
    void diag_tone(uint16_t freq_hz, uint8_t duty_percent, uint16_t duration_ms, uint64_t now_us);
    void diag_burst(uint16_t freq_hz,
                    uint8_t duty_percent,
                    uint16_t on_ms,
                    uint16_t off_ms,
                    uint8_t count,
                    uint64_t now_us);
    void diag_sweep(uint16_t start_hz,
                    uint16_t end_hz,
                    uint8_t duty_percent,
                    uint16_t duration_ms,
                    uint64_t now_us);
    bool diag_suite(const char* name, uint64_t now_us);

    void set_envelope_mode(EnvelopeMode mode) { engine_.set_envelope_mode(mode); }
    EnvelopeMode envelope_mode() const { return engine_.envelope_mode(); }

    void process(uint64_t now_us) { engine_.process(now_us); }
    SoundPriority active_priority() const { return engine_.active_priority(); }
    bool is_playing() const { return engine_.is_playing(); }

private:
    void play_diag_segments(uint8_t count, uint64_t now_us);

    SoundEngine engine_;
    uint8_t volume_percent_ = 80;
    uint8_t alarm_melody_ = 0;
    bool ui_muted_ = false;
    std::array<SoundSegment, 16> diag_segments_{};
};

}  // namespace services
