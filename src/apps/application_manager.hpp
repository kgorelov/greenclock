#pragma once

#include <cstdint>

#include "drivers/button_state_machine.hpp"
#include "ui/application.hpp"
#include "ui/canvas.hpp"

namespace apps {

/**
 * Owns the currently active foreground application and routes input,
 * periodic processing, and dirty-driven rendering to it.
 */
class ApplicationManager {
public:
    void start(ui::IApplication& app);
    void handle_event(const drivers::ButtonEvent& event);
    void process(uint64_t now_us);
    void render_if_needed(ui::Canvas& canvas);

private:
    ui::IApplication* active_app_ = nullptr;
};

}  // namespace apps
