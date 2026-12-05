#include <cassert>
#include <cstdio>
#include <cstring>

#include "drivers/ds3231_codec.hpp"
#include "drivers/pwm_piezo_driver.hpp"
#include "services/alarm_service.hpp"
#include "services/sound/sound_service.hpp"

using drivers::DateTime;
using services::Alarm;
using services::AlarmService;
using services::AlarmState;
using services::SoundPriority;
using services::SoundService;

namespace {

class MockPiezo final : public drivers::IPiezoDriver {
public:
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override {
        active = true;
        last_freq = frequency_hz;
        last_duty = duty_percent;
        ++tone_count;
    }
    void silence() override {
        active = false;
        ++silence_count;
    }

    bool active = false;
    uint32_t last_freq = 0;
    uint8_t last_duty = 0;
    int tone_count = 0;
    int silence_count = 0;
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
    MockPiezo piezo;
    SoundService sound(piezo);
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
    assert(piezo.active);

    alarms.dismiss();
    assert(!alarms.is_ringing());
    assert(!piezo.active);

    dt.second = 30;
    alarms.process(&dt, 31'000'000);
    assert(!alarms.is_ringing());

    dt.day = 30;
    dt.weekday = 1;
    dt.second = 0;
    alarms.process(&dt, 86'400'000'000ULL);
    assert(alarms.is_ringing());
}

void test_melodies_volume_and_hourly_chime() {
    MockPiezo piezo;
    SoundService sound(piezo);
    sound.set_volume_percent(60);
    sound.set_alarm_melody(1);  // classic

    assert(std::strcmp(SoundService::melody_name(0), "gentle") == 0);
    assert(std::strcmp(SoundService::melody_name(1), "classic") == 0);
    assert(std::strcmp(SoundService::melody_name(2), "chime") == 0);
    assert(std::strcmp(SoundService::melody_name(3), "urgent") == 0);
    assert(std::strcmp(SoundService::melody_name(4), "pacman") == 0);
    assert(std::strcmp(SoundService::melody_name(5), "tetris") == 0);
    assert(std::strcmp(SoundService::melody_name(6), "mario") == 0);
    assert(std::strcmp(SoundService::melody_name(7), "mortalkombat") == 0);

    // UI mute policy blocks semantic UI cues when muted.
    sound.set_ui_muted(true);
    sound.play_ui_navigate(50'000);
    assert(!piezo.active);
    sound.set_ui_muted(false);
    sound.play_ui_confirm(55'000);
    assert(piezo.active && sound.active_priority() == SoundPriority::Ui);
    sound.stop_all();

    AlarmService alarms(sound);
    alarms.set_hourly_chime_enabled(true);

    // Top of hour triggers chime when not suppressed.
    DateTime top_hour{2026, 11, 29, 7, 14, 0, 0};
    alarms.process(&top_hour, 100'000, false);
    assert(sound.active_priority() == SoundPriority::Chime);
    assert(piezo.active);
    assert(piezo.last_duty > 0);

    // Same hour must not chime twice.
    sound.stop_all();
    top_hour.second = 1;
    alarms.process(&top_hour, 1'100'000, false);
    assert(sound.active_priority() == SoundPriority::None);

    // Suppressed in Night Mode.
    top_hour.hour = 15;
    top_hour.second = 0;
    alarms.process(&top_hour, 3'600'000'000ULL, true);
    assert(sound.active_priority() == SoundPriority::None);

    // Manual trigger_now plays alarm melody and ignores click interruption.
    alarms.trigger_now(4'000'000'000ULL);
    assert(alarms.is_ringing());
    assert(sound.active_priority() == SoundPriority::Alarm);
    const uint32_t lead_freq = piezo.last_freq;
    assert(lead_freq > 0);

    // Steady tone during first 55 ms burst of 'classic'.
    sound.process(4'000'000'000ULL + 20'000);
    assert(piezo.active);
    assert(piezo.last_freq == lead_freq);

    // Enters silence gap after 55 ms burst.
    sound.process(4'000'000'000ULL + 60'000);
    assert(!piezo.active);

    sound.play_click(4'000'010'000ULL);
    assert(sound.active_priority() == SoundPriority::Alarm);
}

void test_snooze_and_dismiss_state_machine() {
    MockPiezo piezo;
    SoundService sound(piezo);
    AlarmService alarms(sound);

    uint64_t t = 1'000'000ULL;
    assert(alarms.state() == AlarmState::Idle);

    alarms.trigger_now(t);
    assert(alarms.state() == AlarmState::Ringing);
    assert(alarms.is_ringing());
    assert(!alarms.is_snoozed());
    assert(piezo.active);

    // Snooze stops sound for kSnoozeDurationUs (5 minutes).
    alarms.snooze(t + 100'000ULL);
    assert(alarms.state() == AlarmState::Snoozed);
    assert(!alarms.is_ringing());
    assert(alarms.is_snoozed());
    assert(!piezo.active);

    const uint64_t snooze_start = t + 100'000ULL;
    alarms.process(nullptr, snooze_start + AlarmService::kSnoozeDurationUs - 1'000'000ULL);
    assert(alarms.state() == AlarmState::Snoozed);

    alarms.process(nullptr, snooze_start + AlarmService::kSnoozeDurationUs + 500'000ULL);
    assert(alarms.state() == AlarmState::Ringing);
    assert(alarms.is_ringing());
    assert(!alarms.is_snoozed());
    assert(piezo.active);

    // Dismiss returns to Idle and remains stopped after 5+ more minutes.
    alarms.dismiss();
    assert(alarms.state() == AlarmState::Idle);
    assert(!alarms.is_ringing());
    assert(!alarms.is_snoozed());
    assert(!piezo.active);

    alarms.process(nullptr, snooze_start + 2 * AlarmService::kSnoozeDurationUs);
    assert(alarms.state() == AlarmState::Idle);

    // Disabling all alarms cancels snooze.
    alarms.trigger_now(t + 10'000'000ULL);
    alarms.snooze(t + 10'100'000ULL);
    assert(alarms.is_snoozed());
    Alarm disabled{};
    disabled.enabled = false;
    alarms.set_alarm(0, disabled);
    assert(alarms.state() == AlarmState::Idle);
    assert(!alarms.is_snoozed());
}

}  // namespace

int main() {
    test_weekday_matching();
    test_duplicate_suppression_within_same_minute();
    test_melodies_volume_and_hourly_chime();
    test_snooze_and_dismiss_state_machine();

    std::printf("All alarm matching and sound service tests passed.\n");
    return 0;
}
