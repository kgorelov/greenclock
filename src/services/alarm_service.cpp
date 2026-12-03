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
    if (!any_enabled()) {
        snoozed_ = false;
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

    if (snoozed_ && !ringing_ && now_us >= snooze_until_us_) {
        snoozed_ = false;
        snooze_until_us_ = 0;
        ringing_ = true;
        ring_start_us_ = now_us;
        sound_service_.play_alarm(now_us);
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
        snoozed_ = false;
        snooze_until_us_ = 0;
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
    snoozed_ = false;
    snooze_until_us_ = 0;
    ringing_ = true;
    ring_start_us_ = now_us;
    sound_service_.play_alarm(now_us);
}

void AlarmService::snooze(uint64_t now_us) {
    if (!ringing_) {
        return;
    }
    ringing_ = false;
    snoozed_ = true;
    snooze_until_us_ = now_us + kSnoozeDurationUs;
    sound_service_.stop_alarm();
}

void AlarmService::dismiss() {
    if (!ringing_ && !snoozed_) {
        return;
    }
    ringing_ = false;
    snoozed_ = false;
    snooze_until_us_ = 0;
    sound_service_.stop_alarm();
}

bool AlarmService::handle_button_event(const drivers::ButtonEvent& event, uint64_t now_us) {
    const uint8_t btn_bit = static_cast<uint8_t>(1u << static_cast<uint8_t>(event.button));

    if (event.type == drivers::ButtonEventType::Press) {
        if (!ringing_) {
            return false;
        }
        button_gesture_mask_ = static_cast<uint8_t>(button_gesture_mask_ | btn_bit);
        button_action_done_mask_ = static_cast<uint8_t>(button_action_done_mask_ & ~btn_bit);
        button_release_seen_mask_ = static_cast<uint8_t>(button_release_seen_mask_ & ~btn_bit);
        return true;
    }

    const bool in_gesture = (button_gesture_mask_ & btn_bit) != 0;
    if (!in_gesture && !ringing_) {
        return false;
    }

    if (event.type == drivers::ButtonEventType::LongPress) {
        if (ringing_ && (button_action_done_mask_ & btn_bit) == 0) {
            dismiss();
            button_action_done_mask_ = static_cast<uint8_t>(button_action_done_mask_ | btn_bit);
        }
        return true;
    }

    if (event.type == drivers::ButtonEventType::Repeat) {
        return true;
    }

    if (event.type == drivers::ButtonEventType::Click) {
        if (ringing_ && (button_action_done_mask_ & btn_bit) == 0) {
            snooze(now_us);
            button_action_done_mask_ = static_cast<uint8_t>(button_action_done_mask_ | btn_bit);
        }
        if ((button_release_seen_mask_ & btn_bit) != 0 || !in_gesture) {
            button_gesture_mask_ = static_cast<uint8_t>(button_gesture_mask_ & ~btn_bit);
            button_action_done_mask_ = static_cast<uint8_t>(button_action_done_mask_ & ~btn_bit);
            button_release_seen_mask_ = static_cast<uint8_t>(button_release_seen_mask_ & ~btn_bit);
        }
        return true;
    }

    if (event.type == drivers::ButtonEventType::Release) {
        if (!in_gesture) {
            return true;
        }
        button_release_seen_mask_ = static_cast<uint8_t>(button_release_seen_mask_ | btn_bit);
        if ((button_action_done_mask_ & btn_bit) != 0) {
            button_gesture_mask_ = static_cast<uint8_t>(button_gesture_mask_ & ~btn_bit);
            button_action_done_mask_ = static_cast<uint8_t>(button_action_done_mask_ & ~btn_bit);
            button_release_seen_mask_ = static_cast<uint8_t>(button_release_seen_mask_ & ~btn_bit);
        }
        return true;
    }

    return false;
}

}  // namespace services
