#include "services/sound/sound_diagnostics.hpp"

#include <algorithm>

#include "domain/string_utils.hpp"

namespace services {

namespace {

uint8_t clamp_duty(uint8_t duty_percent) {
    return std::min<uint8_t>(duty_percent, 100);
}

}  // namespace

void SoundDiagnostics::dc(uint16_t duration_ms, uint64_t now_us) {
    segments_[0] = {SegmentType::Tone, 2400, 2400, duration_ms, 0, 0, 100};
    sound_.play_preview_segments(segments_.data(), 1, now_us);
}

void SoundDiagnostics::tone(uint16_t freq_hz,
                            uint8_t duty_percent,
                            uint16_t duration_ms,
                            uint64_t now_us) {
    segments_[0] = {
        SegmentType::Tone, freq_hz, freq_hz, duration_ms, 0, 0, clamp_duty(duty_percent)};
    sound_.play_preview_segments(segments_.data(), 1, now_us);
}

void SoundDiagnostics::burst(uint16_t freq_hz,
                             uint8_t duty_percent,
                             uint16_t on_ms,
                             uint16_t off_ms,
                             uint8_t count,
                             uint64_t now_us) {
    if (count == 0 || on_ms == 0) {
        return;
    }
    const uint8_t max_bursts = static_cast<uint8_t>(segments_.size() / 2u);
    const uint8_t n = std::min(count, max_bursts);
    const uint8_t duty = clamp_duty(duty_percent);

    uint8_t idx = 0;
    for (uint8_t i = 0; i < n; ++i) {
        segments_[idx++] = {SegmentType::Tone, freq_hz, freq_hz, on_ms, 0, 0, duty};
        if (off_ms > 0 && (i + 1u) < n) {
            segments_[idx++] = {SegmentType::Silence, 0, 0, off_ms, 0, 0, 0};
        }
    }
    sound_.play_preview_segments(segments_.data(), idx, now_us);
}

void SoundDiagnostics::sweep(uint16_t start_hz,
                             uint16_t end_hz,
                             uint8_t duty_percent,
                             uint16_t duration_ms,
                             uint64_t now_us) {
    segments_[0] = {
        SegmentType::Tone, start_hz, end_hz, duration_ms, 0, 0, clamp_duty(duty_percent)};
    sound_.play_preview_segments(segments_.data(), 1, now_us);
}

bool SoundDiagnostics::suite(std::string_view name, uint64_t now_us) {
    if (domain::eq_ci(name, "freq")) {
        static constexpr std::array<uint16_t, 8> kFreqs = {
            1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000};
        uint8_t idx = 0;
        for (size_t i = 0; i < kFreqs.size(); ++i) {
            segments_[idx++] = {SegmentType::Tone, kFreqs[i], kFreqs[i], 80, 0, 0, 50};
            if (i + 1u < kFreqs.size()) {
                segments_[idx++] = {SegmentType::Silence, 0, 0, 400, 0, 0, 0};
            }
        }
        sound_.play_preview_segments(segments_.data(), idx, now_us);
        return true;
    }

    if (domain::eq_ci(name, "duty")) {
        static constexpr std::array<uint8_t, 8> kDuties = {50, 40, 30, 25, 20, 15, 10, 5};
        uint8_t idx = 0;
        for (size_t i = 0; i < kDuties.size(); ++i) {
            segments_[idx++] = {SegmentType::Tone, 2400, 2400, 120, 0, 0, kDuties[i]};
            if (i + 1u < kDuties.size()) {
                segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
            }
        }
        sound_.play_preview_segments(segments_.data(), idx, now_us);
        return true;
    }

    if (domain::eq_ci(name, "burst")) {
        uint8_t idx = 0;
        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 20, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 40, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 20, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 450, 0, 0, 0};

        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 40, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 80, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 40, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 450, 0, 0, 0};

        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 80, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 120, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 80, 0, 0, 50};
        sound_.play_preview_segments(segments_.data(), idx, now_us);
        return true;
    }

    if (domain::eq_ci(name, "move")) {
        uint8_t idx = 0;
        segments_[idx++] = {SegmentType::Tone, 2400, 2400, 150, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2000, 2500, 150, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2500, 2000, 150, 0, 0, 50};
        segments_[idx++] = {SegmentType::Silence, 0, 0, 350, 0, 0, 0};
        segments_[idx++] = {SegmentType::Tone, 2150, 2150, 75, 0, 0, 50};
        segments_[idx++] = {SegmentType::Tone, 2450, 2450, 75, 0, 0, 50};
        sound_.play_preview_segments(segments_.data(), idx, now_us);
        return true;
    }

    return false;
}

}  // namespace services
