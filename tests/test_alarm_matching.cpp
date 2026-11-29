#include <cassert>
#include <cstdio>

#include "drivers/buzzer.hpp"
#include "drivers/ds3231_codec.hpp"
#include "services/alarm_service.hpp"
#include "services/sound_service.hpp"

using drivers::DateTime;
using services::Alarm;
using services::AlarmService;
using services::SoundPattern;
using services::SoundService;

namespace {

class MockBuzzer final : public drivers::IBuzzer {
public:
    void start() override {
        active = true;
        ++start_count;
    }
    void stop() override {
        active = false;
        ++stop_count;
    }

    bool active = false;
    int start_count = 0;
    int stop_count = 0;
};

void test_weekday_matching() {
    Alarm weekday_alarm{};
    weekday_alarm.enabled = true;
    weekday_alarm.hour = 7;
    weekday_alarm.minute = 30;
    weekday_alarm.weekday_mask = 0x1F;  // Mon..Fri

    DateTime mon{2026, 11, 30, 1, 7, 30, 0};
    DateTime fri{2026, 12, 4, 5, 7, 30, 0};
    DateTime sat{2026, 12, 5, 6, 7, 30, 0};
    DateTime sun{2026, 11, 29, 7, 7, 30, 0};

    assert(AlarmService::matches_datetime(weekday_alarm, mon));
    assert(AlarmService::matches_datetime(weekday_alarm, fri));
    assert(!AlarmService::matches_datetime(weekday_alarm, sat));
    assert(!AlarmService::matches_datetime(weekday_alarm, sun));

    weekday_alarm.enabled = false;
    assert(!AlarmService::matches_datetime(weekday_alarm, mon));
}

void test_duplicate_suppression_within_same_minute() {
    MockBuzzer buzzer;
    SoundService sound(buzzer);
    AlarmService alarms(sound);

    Alarm a{};
    a.enabled = true;
    a.hour = 8;
    a.minute = 15;
    a.weekday_mask = 0x7F;
    alarms.set_alarm(0, a);

    DateTime dt{2026, 11, 29, 7, 8, 15, 0};
    alarms.process(&dt, 1'000'000);
    assert(alarms.is_ringing());
    assert(buzzer.active);

    // Dismiss and re-process within the same minute -> must NOT re-trigger.
    alarms.dismiss();
    assert(!alarms.is_ringing());
    assert(!buzzer.active);

    dt.second = 30;
    alarms.process(&dt, 31'000'000);
    assert(!alarms.is_ringing());

    // Next day at the same time -> triggers again.
    dt.day = 30;
    dt.weekday = 1;
    dt.second = 0;
    alarms.process(&dt, 86'400'000'000ULL);
    assert(alarms.is_ringing());
}

void test_sound_priority_and_auto_dismiss() {
    MockBuzzer buzzer;
    SoundService sound(buzzer);
    AlarmService alarms(sound);

    Alarm a{true, 6, 0, 0x7F};
    alarms.set_alarm(0, a);

    DateTime dt{2026, 11, 29, 7, 6, 0, 0};
    alarms.process(&dt, 0);
    assert(sound.active_pattern() == SoundPattern::Alarm);

    // Button click must not override active alarm.
    sound.play_click(50'000);
    assert(sound.active_pattern() == SoundPattern::Alarm);

    // Pattern step transitions (150ms ON -> OFF).
    sound.process(150'000);
    assert(!buzzer.active);

    // Auto-dismiss after kMaxRingDurationUs.
    alarms.process(&dt, AlarmService::kMaxRingDurationUs);
    assert(!alarms.is_ringing());
    assert(sound.active_pattern() == SoundPattern::None);
}

}  // namespace

int main() {
    test_weekday_matching();
    test_duplicate_suppression_within_same_minute();
    test_sound_priority_and_auto_dismiss();

    std::printf("All alarm matching and sound service tests passed.\n");
    return 0;
}
