#include <cassert>
#include <cstdio>
#include <cstring>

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
    void start_note(uint16_t freq_hz, uint8_t volume_percent) override {
        active = true;
        last_freq = freq_hz;
        last_volume = volume_percent;
        ++start_count;
    }
    void stop() override {
        active = false;
        ++stop_count;
    }

    bool active = false;
    uint16_t last_freq = 0;
    uint8_t last_volume = 0;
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

    alarms.dismiss();
    assert(!alarms.is_ringing());
    assert(!buzzer.active);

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
    MockBuzzer buzzer;
    SoundService sound(buzzer);
    sound.set_volume_percent(60);
    sound.set_alarm_melody(1);  // tetris

    assert(std::strcmp(SoundService::melody_name(0), "pacman") == 0);
    assert(std::strcmp(SoundService::melody_name(1), "tetris") == 0);
    assert(std::strcmp(SoundService::melody_name(2), "mario") == 0);
    assert(std::strcmp(SoundService::melody_name(3), "mortalkombat") == 0);

    AlarmService alarms(sound);
    alarms.set_hourly_chime_enabled(true);

    // Top of hour triggers chime when not suppressed.
    DateTime top_hour{2026, 11, 29, 7, 14, 0, 0};
    alarms.process(&top_hour, 100'000, false);
    assert(sound.active_pattern() == SoundPattern::HourlyChime);
    assert(buzzer.last_volume == 60);

    // Same hour must not chime twice.
    sound.stop_all();
    top_hour.second = 1;
    alarms.process(&top_hour, 1'100'000, false);
    assert(sound.active_pattern() == SoundPattern::None);

    // Suppressed in Night Mode.
    top_hour.hour = 15;
    top_hour.second = 0;
    alarms.process(&top_hour, 3'600'000'000ULL, true);
    assert(sound.active_pattern() == SoundPattern::None);

    // Manual trigger_now plays alarm melody and ignores click interruption.
    alarms.trigger_now(4'000'000'000ULL);
    assert(alarms.is_ringing());
    assert(sound.active_pattern() == SoundPattern::Alarm);
    const uint16_t lead_freq = buzzer.last_freq;
    assert(lead_freq > 0);

    // 2-voice arpeggiation: at slice 2 (2 * 16 ms = 32 ms into the note), voice 2 (bass/harmony) sounds.
    sound.process(4'000'000'000ULL + 2 * SoundService::kArpeggioSliceUs);
    assert(buzzer.active);
    assert(buzzer.last_freq != lead_freq);

    // Articulation gate: near the end of the 400 ms note (after 350 ms gate), buzzer silences briefly.
    sound.process(4'000'000'000ULL + 370'000);
    assert(!buzzer.active);

    sound.play_click(4'000'010'000ULL);
    assert(sound.active_pattern() == SoundPattern::Alarm);
}

}  // namespace

int main() {
    test_weekday_matching();
    test_duplicate_suppression_within_same_minute();
    test_melodies_volume_and_hourly_chime();

    std::printf("All alarm matching and sound service tests passed.\n");
    return 0;
}
