#pragma once

#include "apps/screen.hpp"

namespace apps {

class TempHistoryScreen final : public IScreen {
public:
    static constexpr uint64_t kValueOverlayDurationUs = 2'500'000;

    explicit TempHistoryScreen(ScreenContext& ctx);

    void on_enter(uint64_t now_us) override;
    ScreenAction handle_event(const drivers::ButtonEvent& event) override;
    void process(uint64_t now_us) override;
    void render(ui::Canvas& canvas, bool blink_visible) const override;

private:
    ScreenContext& ctx_;
    bool show_value_ = false;
    uint64_t value_expire_us_ = 0;
};

}  // namespace apps
