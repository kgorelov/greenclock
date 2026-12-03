#pragma once

#include <cstdint>

namespace services {

enum class SegmentType : uint8_t {
    Tone = 0,
    Silence = 1,
};

enum class SoundPriority : uint8_t {
    None = 0,
    Ui = 1,       // Button ticks, navigation, confirm/reject cues
    Chime = 2,    // Hourly bell
    Preview = 3,  // Settings live preview & CLI play/diagnostic tests
    Alarm = 4,    // Active alarm (highest priority)
};

enum class EnvelopeMode : uint8_t {
    None = 0,       // Constant segment duty_percent
    DutyRamp = 1,   // Map linear [0..1] envelope to calibrated [min_duty..target_duty]
    BurstGate = 2,  // Modulate short micro-gates during attack/release
};

struct SoundSegment {
    SegmentType type = SegmentType::Silence;
    uint16_t frequency_start_hz = 0;
    uint16_t frequency_end_hz = 0;  // Equal to frequency_start_hz for constant pitch
    uint16_t duration_ms = 0;
    uint16_t attack_ms = 0;
    uint16_t release_ms = 0;
    uint8_t duty_percent = 50;      // Nominal duty cycle for this segment (1..100)
};

struct SoundPattern {
    const SoundSegment* segments = nullptr;
    uint16_t segment_count = 0;
    SoundPriority priority = SoundPriority::Ui;
    bool allow_same_priority_replace = true;
    bool enable_vibrato = false;    // Gentle ~6 Hz vibrato on sustained notes (>= 180 ms)
    bool enable_harmonics = false;  // Warm onset scoop + PWM harmonic shimmer
    const uint8_t* midi_data = nullptr;
    uint32_t midi_size = 0;
};

}  // namespace services
