#include "apps/application_manager.hpp"

namespace apps {

void ApplicationManager::start(ui::IApplication& app) {
    if (active_app_ == &app) {
        return;
    }
    if (active_app_ != nullptr) {
        active_app_->on_exit();
    }
    active_app_ = &app;
    active_app_->on_enter();
}

void ApplicationManager::handle_event(const drivers::ButtonEvent& event) {
    if (active_app_ != nullptr) {
        active_app_->handle_event(event);
    }
}

void ApplicationManager::process(uint64_t now_us) {
    if (active_app_ != nullptr) {
        active_app_->process(now_us);
    }
}

void ApplicationManager::render_if_needed(ui::Canvas& canvas) {
    if (active_app_ != nullptr && active_app_->needs_render()) {
        active_app_->render(canvas);
    }
}

}  // namespace apps
