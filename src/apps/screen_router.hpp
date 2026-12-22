#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "apps/screen.hpp"
#include "apps/screens/alarm_screen.hpp"
#include "apps/screens/clock_screen.hpp"
#include "apps/screens/date_screen.hpp"
#include "apps/screens/settings_screen.hpp"
#include "apps/screens/temp_history_screen.hpp"
#include "apps/screens/temp_screen.hpp"
#include "ui/application.hpp"
#include "ui/blink_controller.hpp"
#include "ui/frame_buffer.hpp"

namespace apps {

enum class ScreenId : uint8_t {
    Clock = 0,
    Alarm = 1,
    Date = 2,
    Temperature = 3,
    TempHistory = 4,
    Settings = 5,
};

/**
 * Top-level UI router implementing ui::IApplication:
 * - Hosts the 6 independent screens
 * - Handles Back/Next screen cycling, Back LongPress home jump, and idle timeouts
 * - Uses 32-byte FrameBuffer equality diffing for dirty-driven rendering
 * - Applies the global Alarm ringing/snoozed indicator and flash LED overlay
 */
class ScreenRouter final : public ui::IApplication {
public:
    static constexpr uint64_t kBlinkIntervalUs = 400'000;
    static constexpr uint64_t kAlarmFlashIntervalUs = 200'000;
    static constexpr uint64_t kViewIdleTimeoutUs = 30'000'000;
    static constexpr uint64_t kEditIdleTimeoutUs = 15'000'000;
    static constexpr uint64_t kFrameProbeIntervalUs = 50'000;  // 20 Hz diff check

    explicit ScreenRouter(ScreenContext ctx);

    void on_enter() override;
    void on_exit() override {}
    void handle_event(const drivers::ButtonEvent& event) override;
    void process(uint64_t now_us) override;
    void render(ui::Canvas& canvas) override;
    bool needs_render() const override { return dirty_; }
    bool is_editing() const override { return active().is_editing(); }
    void mark_dirty() { dirty_ = true; }

    ScreenId active_screen() const { return static_cast<ScreenId>(active_idx_); }

private:
    IScreen& active() { return *screens_[active_idx_]; }
    const IScreen& active() const { return *screens_[active_idx_]; }
    void switch_to(size_t next_idx, uint64_t now_us);
    void render_into_buffer(ui::FrameBuffer& target) const;

    ScreenContext ctx_;
    ClockScreen clock_screen_;
    AlarmScreen alarm_screen_;
    DateScreen date_screen_;
    TempScreen temp_screen_;
    TempHistoryScreen temp_history_screen_;
    SettingsScreen settings_screen_;
    std::array<IScreen*, 6> screens_;

    size_t active_idx_ = 0;
    uint64_t last_interaction_us_ = 0;
    uint64_t last_probe_us_ = 0;
    ui::BlinkController blink_{};
    ui::FrameBuffer last_frame_{};
    ui::FrameBuffer probe_frame_{};
    bool dirty_ = true;
};

}  // namespace apps
