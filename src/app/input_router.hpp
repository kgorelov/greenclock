#pragma once

#include <array>
#include <cstdint>

#include "drivers/button_state_machine.hpp"
#include "services/alarm_service.hpp"
#include "services/night_mode_service.hpp"
#include "ui/application.hpp"

namespace app {

enum class GestureOwner : uint8_t {
    Ui = 0,
    Alarm = 1,
    NightWake = 2,
};

/**
 * Routes button gestures by assigning exclusive per-button ownership on Press
 * (Alarm > NightWake > Ui), ensuring swallowed gestures never leak trailing
 * Release/Click/LongPress events into the foreground application.
 */
class InputRouter {
public:
    InputRouter(services::AlarmService& alarm,
                services::NightModeService& night_mode,
                ui::IApplication& app);

    /**
     * Routes one button event. Returns true if the event was swallowed by
     * Alarm or NightWake, or false if delivered to the UI application.
     */
    bool handle_event(const drivers::ButtonEvent& event);

    GestureOwner active_owner(drivers::Button button) const;

private:
    struct ButtonGestureState {
        GestureOwner owner = GestureOwner::Ui;
        bool long_press_seen = false;
    };

    GestureOwner claim_gesture_owner(uint64_t now_us);

    services::AlarmService& alarm_;
    services::NightModeService& night_mode_;
    ui::IApplication& app_;
    std::array<ButtonGestureState, drivers::ButtonStateMachine::kButtonCount> gestures_{};
};

}  // namespace app
