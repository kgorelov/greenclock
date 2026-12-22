#pragma once

#include <cstdint>

#include "drivers/button_state_machine.hpp"

namespace ui {

class Canvas;

class IApplication {
public:
    virtual void on_enter() = 0;
    virtual void on_exit() = 0;
    virtual void handle_event(const drivers::ButtonEvent& event) = 0;
    virtual void process(uint64_t now_us) = 0;
    virtual void render(Canvas& canvas) = 0;
    virtual bool needs_render() const = 0;
    virtual bool is_editing() const { return false; }
    virtual ~IApplication() = default;
};

}  // namespace ui
