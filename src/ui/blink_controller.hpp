#pragma once

#include <cstdint>

namespace ui {

/**
 * Tracks blink visibility phase and resets to visible on user interaction.
 */
class BlinkController {
public:
    void reset(uint64_t now_us) {
        visible_ = true;
        last_toggle_us_ = now_us;
    }

    bool update(uint64_t now_us, uint64_t interval_us) {
        if ((now_us - last_toggle_us_) < interval_us) {
            return false;
        }
        last_toggle_us_ = now_us;
        visible_ = !visible_;
        return true;
    }

    bool visible() const { return visible_; }

private:
    bool visible_ = true;
    uint64_t last_toggle_us_ = 0;
};

}  // namespace ui
