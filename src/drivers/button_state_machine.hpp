#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace drivers {

enum class Button : uint8_t {
    Back = 0,
    Next = 1,
    Select = 2,
};

enum class ButtonEventType : uint8_t {
    Press,
    Release,
    Click,
    LongPress,
    Repeat,
};

struct ButtonEvent {
    Button button{};
    ButtonEventType type{};
    uint64_t timestamp_us = 0;
};

struct ButtonConfig {
    uint64_t debounce_us = 30'000;          // 30 ms stable-state debounce
    uint64_t long_press_us = 600'000;       // 600 ms hold threshold
    uint64_t repeat_interval_us = 150'000;  // 150 ms repeat after long press (0 disables)
};

/**
 * Hardware-independent debounce, click, long-press, and repeat state machine
 * for the three logical buttons (Back, Next, Select).
 */
class ButtonStateMachine {
public:
    static constexpr size_t kButtonCount = 3;
    static constexpr size_t kEventQueueCapacity = 16;

    explicit ButtonStateMachine(ButtonConfig config = {});

    void update(const std::array<bool, kButtonCount>& raw_pressed, uint64_t now_us);
    void inject_event(const ButtonEvent& event);
    bool pop_event(ButtonEvent& out);
    bool has_active_state() const;

private:
    struct ChannelState {
        bool initialized = false;
        bool raw_state = false;
        bool debounced_state = false;
        bool long_press_fired = false;
        uint64_t raw_change_us = 0;
        uint64_t press_start_us = 0;
        uint64_t last_repeat_us = 0;
    };

    void update_channel(size_t index, bool raw_pressed, uint64_t now_us);
    void push_event(Button button, ButtonEventType type, uint64_t timestamp_us);

    ButtonConfig config_;
    std::array<ChannelState, kButtonCount> channels_{};

    std::array<ButtonEvent, kEventQueueCapacity> queue_{};
    size_t queue_head_ = 0;
    size_t queue_tail_ = 0;
    size_t queue_count_ = 0;
};

}  // namespace drivers
