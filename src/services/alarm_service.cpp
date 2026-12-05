#include "services/alarm_service.hpp"

namespace services {

AlarmService::AlarmService(SoundService& sound_service) : sound_service_(sound_service) {}

void AlarmService::set_alarm(size_t index, const Alarm& alarm) {
    if (index >= kMaxAlarms) {
        return;
    }
    alarms_[index] = alarm;
    // Allow immediate re-arming if the user edits an alarm for the current minute.
    last_fired_[index].valid = false;
    if (!any_enabled() && state_ == AlarmState::Snoozed) {
        state_ = AlarmState::Idle;
        snooze_until_us_ = 0;
    }
}

const Alarm& AlarmService::get_alarm(size_t index) const {
    return alarms_[index < kMaxAlarms ? index : 0];
}

bool AlarmService::any_enabled() const {
    for (const auto& alarm : alarms_) {
        if (alarm.enabled) {
            return true;
        }
    }
    return false;
}

bool AlarmService::matches_datetime(const Alarm& alarm, const drivers::DateTime& dt) {
    if (!alarm.enabled || !domain::weekday_mask::includes(alarm.weekday_mask, dt.weekday)) {
        return false;
    }
    return dt.hour == alarm.hour && dt.minute == alarm.minute;
}

void AlarmService::process(const drivers::DateTime* current_time, uint64_t now_us, bool suppress_chime) {
    update_active_state(now_us);
    if (current_time == nullptr) {
        return;
    }
    if (!check_scheduled_alarms(*current_time, now_us)) {
        check_hourly_chime(*current_time, now_us, suppress_chime);
    }
}

void AlarmService::trigger_now(uint64_t now_us) {
    start_ringing(now_us);
}

void AlarmService::snooze(uint64_t now_us) {
    if (state_ != AlarmState::Ringing) {
        return;
    }
    state_ = AlarmState::Snoozed;
    snooze_until_us_ = now_us + kSnoozeDurationUs;
    sound_service_.stop_alarm();
}

void AlarmService::dismiss() {
    if (state_ == AlarmState::Idle) {
        return;
    }
    state_ = AlarmState::Idle;
    snooze_until_us_ = 0;
    sound_service_.stop_alarm();
}

void AlarmService::start_ringing(uint64_t now_us) {
    snooze_until_us_ = 0;
    state_ = AlarmState::Ringing;
    ring_start_us_ = now_us;
    sound_service_.play_alarm(now_us);
}

void AlarmService::update_active_state(uint64_t now_us) {
    if (state_ == AlarmState::Ringing && (now_us - ring_start_us_) >= kMaxRingDurationUs) {
        dismiss();
        return;
    }
    if (state_ == AlarmState::Snoozed && now_us >= snooze_until_us_) {
        start_ringing(now_us);
    }
}

bool AlarmService::check_scheduled_alarms(const drivers::DateTime& current_time, uint64_t now_us) {
    bool triggered = false;
    for (size_t i = 0; i < kMaxAlarms; ++i) {
        if (!matches_datetime(alarms_[i], current_time) || last_fired_[i].matches(current_time)) {
            continue;
        }
        last_fired_[i].set_from(current_time);
        start_ringing(now_us);
        triggered = true;
    }
    return triggered;
}

void AlarmService::check_hourly_chime(const drivers::DateTime& current_time,
                                      uint64_t now_us,
                                      bool suppress_chime) {
    if (!hourly_chime_enabled_ || suppress_chime || state_ == AlarmState::Ringing) {
        return;
    }
    if (current_time.minute != 0 || current_time.second > 2 || last_chime_.matches(current_time)) {
        return;
    }
    last_chime_.set_from(current_time);
    sound_service_.play_hourly_chime(now_us);
}

}  // namespace services
