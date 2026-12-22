#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "drivers/ds3231_codec.hpp"
#include "services/config_codec.hpp"
#include "services/night_mode_service.hpp"
#include "services/loop_frequency_meter.hpp"
#include "services/temp_history_service.hpp"

using drivers::DateTime;
using services::NightModeConfig;
using services::NightModeService;
using services::NightOverride;
using services::TempHistoryService;

namespace {

void test_night_mode_window_and_wake() {
    NightModeService nm;
    NightModeConfig cfg{};
    cfg.enabled = true;
    cfg.start_hour = 23;
    cfg.start_minute = 0;
    cfg.end_hour = 7;
    cfg.end_minute = 0;
    nm.set_config(cfg);

    DateTime late{2026, 11, 29, 7, 23, 30, 0};
    DateTime early{2026, 11, 30, 1, 6, 59, 0};
    DateTime day{2026, 11, 30, 1, 7, 0, 0};

    nm.process(&late, 1'000'000);
    assert(nm.is_active());
    assert(nm.is_screen_blanked());
    assert(nm.is_quiet_active());
    assert(nm.brightness_state() == services::NightBrightnessState::Blanked);

    // First button press wakes screen to 10% and consumes press.
    assert(nm.wake_on_button(2'000'000));
    assert(!nm.is_screen_blanked());
    assert(nm.is_screen_dimmed_wake());
    assert(nm.is_quiet_active());
    assert(nm.brightness_state() == services::NightBrightnessState::WakeDim10);

    // Second press resets wake timer but does not consume.
    assert(!nm.wake_on_button(3'000'000));

    // After wake timeout, screen blanks again.
    nm.process(&late, 3'000'000 + NightModeService::kWakeDurationUs);
    assert(nm.is_screen_blanked());

    nm.process(&early, 4'000'000 + NightModeService::kWakeDurationUs);
    assert(nm.is_active());

    nm.process(&day, 5'000'000 + NightModeService::kWakeDurationUs);
    assert(!nm.is_active());
    assert(!nm.is_screen_blanked());
    assert(nm.brightness_state() == services::NightBrightnessState::Normal);

    // ForceOn override works during daytime and blanks immediately even if woken.
    nm.set_override(NightOverride::ForceOn);
    nm.process(&day, 6'000'000 + NightModeService::kWakeDurationUs);
    assert(nm.is_active());
    assert(nm.is_screen_blanked());

    assert(nm.wake_on_button(7'000'000 + NightModeService::kWakeDurationUs));
    assert(nm.is_screen_dimmed_wake());
    nm.set_override(NightOverride::ForceOn);
    assert(nm.is_screen_blanked());
}

void test_temp_history_hourly_ring_buffer() {
    TempHistoryService hist;
    std::array<float, TempHistoryService::kMaxBuckets> out{};

    assert(hist.get_history(out) == 0);

    // Two samples in hour 10: 20.0 and 22.0 -> avg 21.0
    DateTime dt{2026, 11, 29, 7, 10, 0, 0};
    hist.process(&dt, true, 20.0f, 0);
    hist.process(&dt, true, 22.0f, TempHistoryService::kSampleIntervalUs);

    assert(hist.get_history(out) == 1);
    assert(std::fabs(out[0] - 21.0f) < 0.01f);

    // Roll into hour 11 with 25.0 -> 2 buckets: [21.0, 25.0]
    dt.hour = 11;
    hist.process(&dt, true, 25.0f, 2 * TempHistoryService::kSampleIntervalUs);
    assert(hist.get_history(out) == 2);
    assert(std::fabs(out[0] - 21.0f) < 0.01f);
    assert(std::fabs(out[1] - 25.0f) < 0.01f);

    // Fill past 22 buckets -> ring buffer keeps most recent 22.
    uint64_t t = 3 * TempHistoryService::kSampleIntervalUs;
    for (int h = 12; h < 36; ++h) {
        dt.day = 29 + (h / 24);
        dt.hour = h % 24;
        hist.process(&dt, true, static_cast<float>(h), t);
        t += TempHistoryService::kSampleIntervalUs;
    }
    assert(hist.get_history(out) == TempHistoryService::kMaxBuckets);
    assert(std::fabs(out[TempHistoryService::kMaxBuckets - 1] - 35.0f) < 0.01f);
}

void test_loop_frequency_meter_sliding_window() {
    services::LoopFrequencyMeter meter;
    uint64_t t = 0;
    meter.record_tick(t);

    // 100 Hz for 30 seconds (3000 ticks @ 10 ms)
    for (int i = 0; i < 3000; ++i) {
        t += 10'000ULL;
        meter.record_tick(t);
    }
    assert(meter.avg_millihz() >= 99'500u && meter.avg_millihz() <= 100'500u);
    assert(meter.recent_1s_millihz() >= 99'500u && meter.recent_1s_millihz() <= 100'500u);

    // Drop to 1 Hz for 65 seconds: older 100 Hz buckets slide out of the 60 s window
    for (int i = 0; i < 65; ++i) {
        t += 1'000'000ULL;
        meter.record_tick(t);
    }
    assert(meter.window_seconds() >= 59u && meter.window_seconds() <= 61u);
    assert(meter.avg_millihz() >= 950u && meter.avg_millihz() <= 1'050u);
    assert(meter.recent_1s_millihz() == 1'000u);
}

}  // namespace

int main() {
    test_night_mode_window_and_wake();
    test_temp_history_hourly_ring_buffer();
    test_loop_frequency_meter_sliding_window();

    std::printf("All NightMode and TempHistory tests passed.\n");
    return 0;
}
