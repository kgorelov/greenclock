#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "services/sound/sound_service.hpp"
#include "services/sound/sound_types.hpp"

namespace services {

/**
 * Hardware characterisation and bench-test sound pattern generator invoked
 * exclusively by CLI diagnostics (Preview priority, 100% scale).
 */
class SoundDiagnostics {
public:
    explicit SoundDiagnostics(SoundService& sound) : sound_(sound) {}

    void dc(uint16_t duration_ms, uint64_t now_us);
    void tone(uint16_t freq_hz, uint8_t duty_percent, uint16_t duration_ms, uint64_t now_us);
    void burst(uint16_t freq_hz,
               uint8_t duty_percent,
               uint16_t on_ms,
               uint16_t off_ms,
               uint8_t count,
               uint64_t now_us);
    void sweep(uint16_t start_hz,
               uint16_t end_hz,
               uint8_t duty_percent,
               uint16_t duration_ms,
               uint64_t now_us);
    bool suite(std::string_view name, uint64_t now_us);

private:
    SoundService& sound_;
    std::array<SoundSegment, 16> segments_{};
};

}  // namespace services
