#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "drivers/ds3231_codec.hpp"
#include "services/sound/sound_service.hpp"

namespace services {

struct Alarm {
    bool enabled = false;
    uint8_t hour = 7;
    uint8_t minute = 0;
    uint8_t weekday_mask = 0x7F;  // Bit 0=Monday .. Bit 6=Sunday
};

/**
 * Evaluates configured alarms against current wall-clock time, prevents
 * duplicate firing within the same minute, and triggers SoundService.
 */
class AlarmService {
public:
    static constexpr size_t kMaxAlarms = 2;
    static constexpr uint64_t kMaxRingDurationUs = 60'000'000;

    explicit AlarmService(SoundService& sound_service);

    void set_alarm(size_t index, const Alarm& alarm);
    const Alarm& get_alarm(size_t index) const;
    bool any_enabled() const;

    void set_hourly_chime_enabled(bool enabled) { hourly_chime_enabled_ = enabled; }
    bool hourly_chime_enabled() const { return hourly_chime_enabled_; }

    void process(const drivers::DateTime* current_time, uint64_t now_us, bool suppress_chime = false);
    void trigger_now(uint64_t now_us);
    void dismiss();

    bool is_ringing() const { return ringing_; }

    static bool matches_datetime(const Alarm& alarm, const drivers::DateTime& dt);

private:
    struct OccurrenceKey {
        bool valid = false;
        int year = 0;
        int month = 0;
        int day = 0;
        int hour = 0;
        int minute = 0;

        bool equals(const drivers::DateTime& dt) const;
        void set_from(const drivers::DateTime& dt);
    };

    SoundService& sound_service_;
    std::array<Alarm, kMaxAlarms> alarms_{};
    std::array<OccurrenceKey, kMaxAlarms> last_fired_{};
    OccurrenceKey last_chime_{};
    bool hourly_chime_enabled_ = false;
    bool ringing_ = false;
    uint64_t ring_start_us_ = 0;
};

}  // namespace services
