#pragma once

#include "apps/screen.hpp"

namespace apps {

class TempScreen final : public IScreen {
public:
    explicit TempScreen(ScreenContext& ctx);

    ScreenAction handle_event(const drivers::ButtonEvent& event) override;
    void render(ui::Canvas& canvas, bool blink_visible) const override;

private:
    ScreenContext& ctx_;
};

}  // namespace apps
