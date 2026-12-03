#include <cassert>
#include <cstdio>

#include "services/sound/sound_engine.hpp"

using drivers::IPiezoDriver;
using services::EnvelopeMode;
using services::SegmentType;
using services::SoundEngine;
using services::SoundPattern;
using services::SoundPriority;
using services::SoundSegment;

namespace {

class MockPiezoDriver final : public IPiezoDriver {
public:
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override {
        active = true;
        last_freq_hz = frequency_hz;
        last_duty_percent = duty_percent;
        ++tone_calls;
    }

    void silence() override {
        active = false;
        ++silence_calls;
    }

    bool active = false;
    uint32_t last_freq_hz = 0;
    uint8_t last_duty_percent = 0;
    int tone_calls = 0;
    int silence_calls = 0;
};

void test_constant_tones_silence_and_completion() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    static constexpr SoundSegment kSegs[] = {
        {SegmentType::Tone, 2200, 2200, 20, 0, 0, 50},
        {SegmentType::Silence, 0, 0, 30, 0, 0, 0},
        {SegmentType::Tone, 2400, 2400, 25, 0, 0, 80},
    };
    const SoundPattern pattern{kSegs, 3, SoundPriority::Chime, true};

    const uint64_t t0 = 1'000'000ULL;
    assert(engine.request(pattern, false, 100, t0));
    assert(engine.is_playing());
    assert(engine.active_priority() == SoundPriority::Chime);
    assert(drv.active);
    assert(drv.last_freq_hz == 2200);
    assert(drv.last_duty_percent == 50);

    // Still in segment 0 at +19 ms
    engine.process(t0 + 19'000ULL);
    assert(drv.active && drv.last_freq_hz == 2200);

    // Enters explicit Silence segment 1 at +20 ms
    engine.process(t0 + 20'000ULL);
    assert(engine.is_playing());
    assert(!drv.active);

    // Still silent at +49 ms
    engine.process(t0 + 49'000ULL);
    assert(!drv.active);

    // Enters segment 2 at +50 ms (volume_percent=100 -> 80% duty)
    engine.process(t0 + 50'000ULL);
    assert(drv.active);
    assert(drv.last_freq_hz == 2400);
    assert(drv.last_duty_percent == 80);

    // Completes at +75 ms -> silenced and idle
    engine.process(t0 + 75'000ULL);
    assert(!engine.is_playing());
    assert(engine.active_priority() == SoundPriority::None);
    assert(!drv.active);
}

void test_linear_sweeps_up_and_down() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    static constexpr SoundSegment kSweepSegs[] = {
        {SegmentType::Tone, 1950, 2450, 100, 0, 0, 50},  // +500 Hz over 100 ms
        {SegmentType::Tone, 2500, 2000, 100, 0, 0, 50},  // -500 Hz over 100 ms
    };
    const SoundPattern pattern{kSweepSegs, 2, SoundPriority::Preview, true};

    const uint64_t t0 = 500'000ULL;
    assert(engine.request(pattern, false, 100, t0));
    assert(drv.last_freq_hz == 1950);

    engine.process(t0 + 25'000ULL);
    assert(drv.last_freq_hz == 2075);

    engine.process(t0 + 50'000ULL);
    assert(drv.last_freq_hz == 2200);

    engine.process(t0 + 99'000ULL);
    assert(drv.last_freq_hz == 2445);

    // Downward sweep starts at +100 ms
    engine.process(t0 + 100'000ULL);
    assert(drv.last_freq_hz == 2500);

    engine.process(t0 + 150'000ULL);
    assert(drv.last_freq_hz == 2250);

    engine.process(t0 + 190'000ULL);
    assert(drv.last_freq_hz == 2050);

    engine.process(t0 + 200'000ULL);
    assert(!engine.is_playing());
    assert(!drv.active);
}

void test_priority_preemption_and_same_priority_rules() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    static constexpr SoundSegment kTickSeg[] = {
        {SegmentType::Tone, 2200, 2200, 10, 0, 0, 30},
    };
    static constexpr SoundSegment kConfirmSeg[] = {
        {SegmentType::Tone, 2450, 2450, 30, 0, 0, 40},
    };
    static constexpr SoundSegment kChimeSeg[] = {
        {SegmentType::Tone, 2000, 2000, 60, 0, 0, 50},
    };
    static constexpr SoundSegment kPreviewSeg[] = {
        {SegmentType::Tone, 2300, 2300, 80, 0, 0, 50},
    };
    static constexpr SoundSegment kAlarmSeg[] = {
        {SegmentType::Tone, 2400, 2400, 50, 0, 0, 60},
    };

    const SoundPattern ui_tick{kTickSeg, 1, SoundPriority::Ui, false};
    const SoundPattern ui_confirm{kConfirmSeg, 1, SoundPriority::Ui, true};
    const SoundPattern chime{kChimeSeg, 1, SoundPriority::Chime, true};
    const SoundPattern preview{kPreviewSeg, 1, SoundPriority::Preview, true};
    const SoundPattern alarm{kAlarmSeg, 1, SoundPriority::Alarm, true};

    const uint64_t t0 = 100'000ULL;
    assert(engine.request(ui_tick, false, 100, t0));
    assert(drv.last_freq_hz == 2200);

    // Same-priority UiTick with allow_same_priority_replace=false must NOT restart mid-pulse.
    assert(!engine.request(ui_tick, false, 100, t0 + 2'000ULL));
    assert(drv.last_freq_hz == 2200);

    // UiConfirm with allow_same_priority_replace=true cleanly supersedes UiTick.
    assert(engine.request(ui_confirm, false, 100, t0 + 3'000ULL));
    assert(drv.last_freq_hz == 2450);

    // Chime preempts Ui, Preview preempts Chime, Alarm preempts Preview.
    assert(engine.request(chime, false, 100, t0 + 5'000ULL));
    assert(engine.active_priority() == SoundPriority::Chime);
    assert(drv.last_freq_hz == 2000);

    assert(engine.request(preview, false, 100, t0 + 6'000ULL));
    assert(engine.active_priority() == SoundPriority::Preview);
    assert(drv.last_freq_hz == 2300);

    assert(engine.request(alarm, true, 100, t0 + 7'000ULL));
    assert(engine.active_priority() == SoundPriority::Alarm);
    assert(drv.last_freq_hz == 2400);

    // Lower-priority requests are dropped during Alarm.
    assert(!engine.request(ui_confirm, false, 100, t0 + 8'000ULL));
    assert(!engine.request(chime, false, 100, t0 + 9'000ULL));
    assert(!engine.request(preview, false, 100, t0 + 10'000ULL));
    assert(engine.active_priority() == SoundPriority::Alarm);
    assert(drv.last_freq_hz == 2400);
}

void test_looping_and_stop_silence() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    static constexpr SoundSegment kLoopSegs[] = {
        {SegmentType::Tone, 2200, 2200, 40, 0, 0, 50},
        {SegmentType::Silence, 0, 0, 60, 0, 0, 0},
    };
    const SoundPattern pattern{kLoopSegs, 2, SoundPriority::Alarm, true};

    const uint64_t t0 = 2'000'000ULL;
    assert(engine.request(pattern, true, 100, t0));
    assert(drv.active);

    engine.process(t0 + 40'000ULL);
    assert(!drv.active);

    // Wraps cleanly to segment 0 on next cycle at +100 ms
    engine.process(t0 + 100'000ULL);
    assert(engine.is_playing());
    assert(drv.active);
    assert(drv.last_freq_hz == 2200);

    // Wraps again at +200 ms
    engine.process(t0 + 150'000ULL);
    assert(!drv.active);
    engine.process(t0 + 210'000ULL);
    assert(drv.active);

    // Explicit stop() guarantees silence()
    engine.stop();
    assert(!engine.is_playing());
    assert(engine.active_priority() == SoundPriority::None);
    assert(!drv.active);
}

void test_delayed_loop_catchup_and_error_paths() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    // 4 short 10 ms segments (40 ms total) + 1 final 20 ms segment = 60 ms total.
    static constexpr SoundSegment kShortSegs[] = {
        {SegmentType::Tone, 2000, 2000, 10, 0, 0, 50},
        {SegmentType::Silence, 0, 0, 10, 0, 0, 0},
        {SegmentType::Tone, 2200, 2200, 10, 0, 0, 50},
        {SegmentType::Silence, 0, 0, 10, 0, 0, 0},
        {SegmentType::Tone, 2400, 2400, 20, 0, 0, 50},
    };
    const SoundPattern pattern{kShortSegs, 5, SoundPriority::Preview, true};

    const uint64_t t0 = 10'000ULL;
    assert(engine.request(pattern, false, 100, t0));
    assert(drv.last_freq_hz == 2000);

    // Simulate a 50 ms stall in the cooperative loop: should jump straight to segment 4 (2400 Hz).
    engine.process(t0 + 50'000ULL);
    assert(engine.is_playing());
    assert(drv.active);
    assert(drv.last_freq_hz == 2400);

    // Completes at +60 ms
    engine.process(t0 + 60'000ULL);
    assert(!engine.is_playing());
    assert(!drv.active);

    // Degenerate zero-duration and null patterns are rejected and keep driver silent.
    static constexpr SoundSegment kZeroSegs[] = {
        {SegmentType::Tone, 2400, 2400, 0, 0, 0, 50},
    };
    const SoundPattern zero_pattern{kZeroSegs, 1, SoundPriority::Ui, true};
    const SoundPattern null_pattern{nullptr, 2, SoundPriority::Ui, true};
    const SoundPattern none_prio{kShortSegs, 5, SoundPriority::None, true};

    assert(!engine.request(zero_pattern, true, 100, t0 + 70'000ULL));
    assert(!engine.request(null_pattern, false, 100, t0 + 70'000ULL));
    assert(!engine.request(none_prio, false, 100, t0 + 70'000ULL));
    assert(!engine.is_playing());
    assert(!drv.active);
}

void test_volume_scaling_and_envelope_hook() {
    MockPiezoDriver drv;
    SoundEngine engine(drv);

    // Default envelope mode is DutyRamp for smooth musical articulation.
    assert(engine.envelope_mode() == EnvelopeMode::DutyRamp);

    static constexpr SoundSegment kSeg2400[] = {
        {SegmentType::Tone, 2400, 2400, 100, 20, 20, 100},
    };
    static constexpr SoundSegment kSeg880[] = {
        {SegmentType::Tone, 880, 880, 200, 20, 30, 80},
    };
    const SoundPattern pat2400{kSeg2400, 1, SoundPriority::Preview, true};
    const SoundPattern pat880{kSeg880, 1, SoundPriority::Preview, true};

    // Frequency-aware pulse-width floor: 880 Hz allows lower duty than 2400 Hz.
    const uint8_t floor_880 = SoundEngine::min_audible_duty_for_freq(880);
    const uint8_t floor_2400 = SoundEngine::min_audible_duty_for_freq(2400);
    assert(floor_880 < floor_2400);
    assert(floor_2400 >= 45);

    // Calibrated volume mapping across 10..100% is strictly monotonic at both 880 Hz and 2400 Hz.
    engine.set_envelope_mode(EnvelopeMode::None);
    uint8_t prev_duty = 0;
    for (uint8_t vol = 10; vol <= 100; vol += 10) {
        assert(engine.request(pat2400, false, vol, 0));
        assert(drv.last_duty_percent >= floor_2400);
        assert(drv.last_duty_percent > prev_duty);
        prev_duty = drv.last_duty_percent;
    }
    assert(prev_duty == 100);

    prev_duty = 0;
    for (uint8_t vol = 10; vol <= 100; vol += 10) {
        assert(engine.request(pat880, false, vol, 0));
        assert(drv.last_duty_percent >= floor_880);
        assert(drv.last_duty_percent > prev_duty);
        prev_duty = drv.last_duty_percent;
    }
    assert(prev_duty == 80);

    // DutyRamp: ramps from floor_2400 at t=0 up to target_duty at peak, then decays softly.
    engine.set_envelope_mode(EnvelopeMode::DutyRamp);
    assert(engine.request(pat2400, false, 100, 100'000ULL));
    assert(drv.last_duty_percent == floor_2400);
    engine.process(100'000ULL + 10'000ULL);  // mid-attack
    assert(drv.last_duty_percent > floor_2400 && drv.last_duty_percent < 100);
    engine.process(100'000ULL + 20'000ULL);  // peak at end of attack
    assert(drv.last_duty_percent == 100);
    engine.process(100'000ULL + 90'000ULL);  // mid-release
    assert(drv.last_duty_percent >= floor_2400 && drv.last_duty_percent < 100);

    // BurstGate: micro-gates during attack, solid at peak.
    engine.set_envelope_mode(EnvelopeMode::BurstGate);
    assert(engine.request(pat2400, false, 100, 200'000ULL));
    assert(!drv.active);  // env_q8 == 0 at t=0 -> gated off
    engine.process(200'000ULL + 20'000ULL);  // peak -> solid
    assert(drv.active && drv.last_duty_percent == 100);

    // Expressive vibrato + harmonics: onset scoop + sustained vibrato + duty shimmer.
    engine.set_envelope_mode(EnvelopeMode::DutyRamp);
    static constexpr SoundSegment kExprSeg[] = {
        {SegmentType::Tone, 1000, 1000, 240, 10, 30, 80},
    };
    const SoundPattern expr_pat{kExprSeg, 1, SoundPriority::Preview, true, true, true};
    assert(engine.request(expr_pat, false, 100, 300'000ULL));
    assert(drv.last_freq_hz < 1000);  // Warm onset pitch scoop (-1.4%)
    engine.process(300'000ULL + 85'000ULL);  // Vibrato +peak (+40 ms after 45 ms onset)
    assert(drv.last_freq_hz == 1006);
    engine.process(300'000ULL + 165'000ULL);  // Vibrato -peak (+120 ms after 45 ms onset)
    assert(drv.last_freq_hz == 994);

    engine.stop();
    assert(!drv.active);
}

}  // namespace

int main() {
    test_constant_tones_silence_and_completion();
    test_linear_sweeps_up_and_down();
    test_priority_preemption_and_same_priority_rules();
    test_looping_and_stop_silence();
    test_delayed_loop_catchup_and_error_paths();
    test_volume_scaling_and_envelope_hook();

    std::printf("All SoundEngine host tests passed.\n");
    return 0;
}
