#include "services/alarm_service.hpp"

namespace services {

bool AlarmService::OccurrenceKey::equals(const drivers::DateTime& dt) const {
    return valid && year == dt.year && month == dt.month && day == dt.day &&
           hour == dt.hour && minute == dt.minute;
}

void AlarmService::OccurrenceKey::set_from(const drivers::DateTime& dt) {
    valid = true;
    year = dt.year;
    month = dt.month;
    day = dt.day;
    hour = dt.hour;
    minute = dt.minute;
}

AlarmService::AlarmService(SoundService& sound_service) : sound_service_(sound_service) {}

void AlarmService::set_alarm(size_t index, const Alarm& alarm) {
    if (index >= kMaxAlarms) {
        return;
    }
    alarms_[index] = alarm;
    // Allow immediate re-arming if the user edits an alarm for the current minute.
    last_fired_[index].valid = false;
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
    if (!alarm.enabled) {
        return false;
    }
    if (dt.weekday < 1 || dt.weekday > 7) {
        return false;
    }
    const uint8_t weekday_bit = static_cast<uint8_t>(1u << static_cast<unsigned>(dt.weekday - 1));
    if ((alarm.weekday_mask & weekday_bit) == 0) {
        return false;
    }
    return dt.hour == alarm.hour && dt.minute == alarm.minute;
}

void AlarmService::process(const drivers::DateTime* current_time, uint64_t now_us, bool suppress_chime) {
    if (ringing_ && (now_us - ring_start_us_) >= kMaxRingDurationUs) {
        dismiss();
    }

    if (current_time == nullptr) {
        return;
    }

    bool alarm_triggered = false;
    for (size_t i = 0; i < kMaxAlarms; ++i) {
        if (!matches_datetime(alarms_[i], *current_time)) {
            continue;
        }
        if (last_fired_[i].equals(*current_time)) {
            continue;
        }
        last_fired_[i].set_from(*current_time);
        ringing_ = true;
        ring_start_us_ = now_us;
        sound_service_.play_alarm(now_us);
        alarm_triggered = true;
    }

    if (!alarm_triggered && hourly_chime_enabled_ && !suppress_chime &&
        current_time->minute == 0 && current_time->second <= 2 && !ringing_) {
        if (!last_chime_.equals(*current_time)) {
            last_chime_.set_from(*current_time);
            sound_service_.play_hourly_chime(now_us);
        }
    }
}

void AlarmService::trigger_now(uint64_t now_us) {
    ringing_ = true;
    ring_start_us_ = now_us;
    sound_service_.play_alarm(now_us);
}

void AlarmService::dismiss() {
    if (!ringing_) {
        return;
    }
    ringing_ = false;
    sound_service_.stop_alarm();
}

}  // namespace services
