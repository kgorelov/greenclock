#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "domain/app_config.hpp"
#include "domain/time_types.hpp"
#include "drivers/button_state_machine.hpp"
#include "drivers/ds3231_codec.hpp"
#include "services/sound/sound_service.hpp"

namespace services {

using domain::Alarm;

/**
 * Evaluates configured alarms against current wall-clock time, prevents
 * duplicate firing within the same minute, and triggers SoundService.
 */
class AlarmService {
public:
    static constexpr size_t kMaxAlarms = 2;
    static constexpr uint64_t kMaxRingDurationUs = 60'000'000;
    static constexpr uint64_t kSnoozeDurationUs = 5ULL * 60ULL * 1'000'000ULL;

    explicit AlarmService(SoundService& sound_service);

    void set_alarm(size_t index, const Alarm& alarm);
    const Alarm& get_alarm(size_t index) const;
    bool any_enabled() const;

    void set_hourly_chime_enabled(bool enabled) { hourly_chime_enabled_ = enabled; }
    bool hourly_chime_enabled() const { return hourly_chime_enabled_; }

    void process(const drivers::DateTime* current_time, uint64_t now_us, bool suppress_chime = false);
    void trigger_now(uint64_t now_us);
    void snooze(uint64_t now_us);
    void dismiss();

    /**
     * Handles button gestures while the alarm is ringing:
     * - Short press (Click) on any button pauses (snoozes) the alarm for 5 minutes.
     * - Long press (LongPress) on any button stops (dismisses) the alarm.
     * All events belonging to the alarm gesture (Press/Release/Click/LongPress/Repeat)
     * are swallowed so the underlying UI never sees them.
     */
    bool handle_button_event(const drivers::ButtonEvent& event, uint64_t now_us);

    bool is_ringing() const { return ringing_; }
    bool is_snoozed() const { return snoozed_; }

    static bool matches_datetime(const Alarm& alarm, const drivers::DateTime& dt);

private:
    SoundService& sound_service_;
    std::array<Alarm, kMaxAlarms> alarms_{};
    std::array<domain::MinuteKey, kMaxAlarms> last_fired_{};
    domain::MinuteKey last_chime_{};
    bool hourly_chime_enabled_ = false;
    bool ringing_ = false;
    bool snoozed_ = false;
    uint64_t ring_start_us_ = 0;
    uint64_t snooze_until_us_ = 0;
    uint8_t button_gesture_mask_ = 0;
    uint8_t button_action_done_mask_ = 0;
    uint8_t button_release_seen_mask_ = 0;
};

}  // namespace services
