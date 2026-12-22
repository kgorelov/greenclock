#include "app/input_router.hpp"

#include <cstddef>

namespace app {

InputRouter::InputRouter(services::AlarmService& alarm,
                         services::NightModeService& night_mode,
                         ui::IApplication& app)
    : alarm_(alarm), night_mode_(night_mode), app_(app) {}

GestureOwner InputRouter::active_owner(drivers::Button button) const {
    const size_t idx = static_cast<size_t>(button);
    if (idx >= gestures_.size()) {
        return GestureOwner::Ui;
    }
    return gestures_[idx].owner;
}

GestureOwner InputRouter::claim_gesture_owner(uint64_t now_us) {
    if (alarm_.is_ringing()) {
        if (night_mode_.is_screen_blanked()) {
            night_mode_.wake_on_button(now_us);
        }
        return GestureOwner::Alarm;
    }
    if (night_mode_.wake_on_button(now_us)) {
        return GestureOwner::NightWake;
    }
    return GestureOwner::Ui;
}

bool InputRouter::handle_event(const drivers::ButtonEvent& event) {
    const size_t idx = static_cast<size_t>(event.button);
    if (idx >= gestures_.size()) {
        return false;
    }

    ButtonGestureState& gesture = gestures_[idx];

    if (event.type == drivers::ButtonEventType::Press) {
        gesture.long_press_seen = false;
        gesture.owner = claim_gesture_owner(event.timestamp_us);
        if (gesture.owner != GestureOwner::Ui) {
            return true;
        }
        app_.handle_event(event);
        return false;
    }

    const GestureOwner owner = gesture.owner;
    if (event.type == drivers::ButtonEventType::LongPress) {
        gesture.long_press_seen = true;
    }

    const bool gesture_finished =
        (event.type == drivers::ButtonEventType::Click) ||
        (event.type == drivers::ButtonEventType::Release && gesture.long_press_seen);

    if (owner == GestureOwner::Alarm) {
        if (event.type == drivers::ButtonEventType::LongPress) {
            alarm_.dismiss();
        } else if (event.type == drivers::ButtonEventType::Click) {
            alarm_.snooze(event.timestamp_us);
        }
        if (gesture_finished) {
            gesture = ButtonGestureState{};
        }
        return true;
    }

    if (owner == GestureOwner::NightWake) {
        if (gesture_finished) {
            gesture = ButtonGestureState{};
        }
        return true;
    }

    // Allow long-pressing Back/Cancel to dismiss a snoozed alarm without
    // swallowing short Back clicks needed for normal UI navigation.
    if (owner == GestureOwner::Ui &&
        event.button == drivers::Button::Back &&
        event.type == drivers::ButtonEventType::LongPress &&
        alarm_.is_snoozed()) {
        alarm_.dismiss();
        gesture.owner = GestureOwner::Alarm;
        return true;
    }

    // Allow long-pressing Next (when not editing a field) to toggle enforced
    // night mode without swallowing short Next clicks or edit auto-repeat.
    if (owner == GestureOwner::Ui &&
        event.button == drivers::Button::Next &&
        event.type == drivers::ButtonEventType::LongPress &&
        !app_.is_editing()) {
        if (night_mode_.override_mode() == services::NightOverride::ForceOn) {
            night_mode_.set_override(services::NightOverride::Auto);
        } else {
            night_mode_.set_override(services::NightOverride::ForceOn);
        }
        gesture.owner = GestureOwner::NightWake;
        return true;
    }

    app_.handle_event(event);
    if (gesture_finished) {
        gesture = ButtonGestureState{};
    }
    return false;
}

}  // namespace app
