#include "drivers/button_state_machine.hpp"

namespace drivers {

ButtonStateMachine::ButtonStateMachine(ButtonConfig config) : config_(config) {}

void ButtonStateMachine::update(const std::array<bool, kButtonCount>& raw_pressed, uint64_t now_us) {
    for (size_t i = 0; i < kButtonCount; ++i) {
        update_channel(i, raw_pressed[i], now_us);
    }
}

void ButtonStateMachine::inject_event(const ButtonEvent& event) {
    push_event(event.button, event.type, event.timestamp_us);
}

bool ButtonStateMachine::pop_event(ButtonEvent& out) {
    if (queue_count_ == 0) {
        return false;
    }
    out = queue_[queue_head_];
    queue_head_ = (queue_head_ + 1) % kEventQueueCapacity;
    --queue_count_;
    return true;
}

bool ButtonStateMachine::has_active_state() const {
    if (queue_count_ > 0) {
        return true;
    }
    for (const ChannelState& ch : channels_) {
        if (ch.raw_state || ch.debounced_state) {
            return true;
        }
    }
    return false;
}

void ButtonStateMachine::update_channel(size_t index, bool raw_pressed, uint64_t now_us) {
    ChannelState& ch = channels_[index];
    const auto button = static_cast<Button>(index);

    if (!ch.initialized) {
        ch.initialized = true;
        ch.raw_state = raw_pressed;
        ch.debounced_state = raw_pressed;
        ch.raw_change_us = now_us;
        return;
    }

    if (raw_pressed != ch.raw_state) {
        ch.raw_state = raw_pressed;
        ch.raw_change_us = now_us;
    }

    if (ch.raw_state != ch.debounced_state && (now_us - ch.raw_change_us) >= config_.debounce_us) {
        ch.debounced_state = ch.raw_state;
        if (ch.debounced_state) {
            ch.press_start_us = now_us;
            ch.long_press_fired = false;
            ch.last_repeat_us = now_us;
            push_event(button, ButtonEventType::Press, now_us);
        } else {
            push_event(button, ButtonEventType::Release, now_us);
            if (!ch.long_press_fired) {
                push_event(button, ButtonEventType::Click, now_us);
            }
        }
    }

    if (ch.debounced_state) {
        if (!ch.long_press_fired && (now_us - ch.press_start_us) >= config_.long_press_us) {
            ch.long_press_fired = true;
            ch.last_repeat_us = now_us;
            push_event(button, ButtonEventType::LongPress, now_us);
        } else if (ch.long_press_fired && config_.repeat_interval_us > 0 &&
                   (now_us - ch.last_repeat_us) >= config_.repeat_interval_us) {
            ch.last_repeat_us = now_us;
            push_event(button, ButtonEventType::Repeat, now_us);
        }
    }
}

void ButtonStateMachine::push_event(Button button, ButtonEventType type, uint64_t timestamp_us) {
    if (queue_count_ >= kEventQueueCapacity) {
        return;
    }
    queue_[queue_tail_] = ButtonEvent{button, type, timestamp_us};
    queue_tail_ = (queue_tail_ + 1) % kEventQueueCapacity;
    ++queue_count_;
}

}  // namespace drivers
