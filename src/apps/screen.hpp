#pragma once

#include <cstdint>

#include "domain/app_config.hpp"
#include "drivers/button_state_machine.hpp"
#include "services/alarm_service.hpp"
#include "services/brightness_service.hpp"
#include "services/clock_service.hpp"
#include "services/loop_frequency_meter.hpp"
#include "services/night_mode_service.hpp"
#include "services/settings_coordinator.hpp"
#include "services/sound/sound_service.hpp"
#include "services/temp_history_service.hpp"
#include "ui/canvas.hpp"

namespace apps {

struct ScreenContext {
    services::ClockService& clock;
    services::AlarmService& alarm;
    services::BrightnessService& brightness;
    services::SoundService& sound;
    services::NightModeService& night_mode;
    services::TempHistoryService& temp_history;
    services::SettingsCoordinator& settings;
    domain::AppConfig& config;
    const services::LoopFrequencyMeter* loop_freq = nullptr;
};

enum class ScreenAction : uint8_t {
    None = 0,
    Consumed = 1,
    CycleNextScreen = 2,
    CyclePrevScreen = 3,
    JumpHome = 4,
};

/**
 * Interface for one foreground screen/mode hosted by ScreenRouter.
 */
class IScreen {
public:
    virtual void on_enter(uint64_t now_us) { (void)now_us; }
    virtual void on_exit() {}
    virtual bool is_editing() const { return false; }
    virtual bool wants_blink() const { return is_editing(); }
    virtual void cancel_edit() {}
    virtual ScreenAction handle_event(const drivers::ButtonEvent& event) = 0;
    virtual void process(uint64_t now_us) { (void)now_us; }
    virtual void render(ui::Canvas& canvas, bool blink_visible) const = 0;
    virtual ~IScreen() = default;
};

}  // namespace apps
