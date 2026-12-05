#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "domain/app_config.hpp"
#include "domain/time_types.hpp"
#include "drivers/ds3231_codec.hpp"
#include "services/sound/sound_service.hpp"

namespace services {

using domain::Alarm;

enum class AlarmState : uint8_t {
    Idle = 0,
    Ringing = 1,
    Snoozed = 2,
};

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

    AlarmState state() const { return state_; }
    bool is_ringing() const { return state_ == AlarmState::Ringing; }
    bool is_snoozed() const { return state_ == AlarmState::Snoozed; }

    static bool matches_datetime(const Alarm& alarm, const drivers::DateTime& dt);

private:
    void start_ringing(uint64_t now_us);
    void update_active_state(uint64_t now_us);
    bool check_scheduled_alarms(const drivers::DateTime& current_time, uint64_t now_us);
    void check_hourly_chime(const drivers::DateTime& current_time, uint64_t now_us, bool suppress_chime);

    SoundService& sound_service_;
    std::array<Alarm, kMaxAlarms> alarms_{};
    std::array<domain::MinuteKey, kMaxAlarms> last_fired_{};
    domain::MinuteKey last_chime_{};
    bool hourly_chime_enabled_ = false;
    AlarmState state_ = AlarmState::Idle;
    uint64_t ring_start_us_ = 0;
    uint64_t snooze_until_us_ = 0;
};

}  // namespace services
