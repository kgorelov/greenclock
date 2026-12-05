#include "apps/screens/temp_history_screen.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "board_pico_clock_green.hpp"
#include "domain/temperature.hpp"

namespace apps {

TempHistoryScreen::TempHistoryScreen(ScreenContext& ctx) : ctx_(ctx) {}

void TempHistoryScreen::on_enter(uint64_t) {
    show_value_ = false;
}

ScreenAction TempHistoryScreen::handle_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        show_value_ = !show_value_;
        value_expire_us_ = event.timestamp_us + kValueOverlayDurationUs;
        ctx_.sound.play_ui_tick(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::None;
}

void TempHistoryScreen::process(uint64_t now_us) {
    if (show_value_ && now_us >= value_expire_us_) {
        show_value_ = false;
    }
}

void TempHistoryScreen::render(ui::Canvas& canvas, bool) const {
    std::array<float, services::TempHistoryService::kMaxBuckets> history{};
    const size_t count = ctx_.temp_history.get_history(history);
    if (count == 0) {
        canvas.text(0, 0, "NO H");
        return;
    }

    if (show_value_) {
        const bool is_f = (ctx_.config.temp_unit == domain::TempUnit::Fahrenheit);
        canvas.set_indicator(is_f ? ui::StatusIndicator::Fahrenheit : ui::StatusIndicator::Celsius, true);
        char buf[10]{};
        domain::format_temperature_whole(history[count - 1u], ctx_.config.temp_unit, buf, sizeof(buf));
        canvas.text(3, 0, buf);
        return;
    }

    float min_c = history[0];
    float max_c = history[0];
    for (size_t i = 1; i < count; ++i) {
        min_c = std::min(min_c, history[i]);
        max_c = std::max(max_c, history[i]);
    }
    if ((max_c - min_c) < 2.0f) {
        const float mid = 0.5f * (min_c + max_c);
        min_c = mid - 1.0f;
        max_c = mid + 1.0f;
    }

    const int start_x = board::kTextViewportWidth - static_cast<int>(count);
    for (size_t i = 0; i < count; ++i) {
        const float norm = (history[i] - min_c) / (max_c - min_c);
        int height = 1 + static_cast<int>(std::round(norm * static_cast<float>(board::kTextViewportHeight - 1)));
        height = std::clamp(height, 1, board::kTextViewportHeight);
        const int x = start_x + static_cast<int>(i);
        const int y_top = board::kTextViewportHeight - height;
        canvas.vline_viewport(x, y_top, board::kTextViewportHeight - 1, true);
    }
}

}  // namespace apps
