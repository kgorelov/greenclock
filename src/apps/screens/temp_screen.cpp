#include "apps/screens/temp_screen.hpp"

#include "domain/temperature.hpp"

namespace apps {

TempScreen::TempScreen(ScreenContext& ctx) : ctx_(ctx) {}

ScreenAction TempScreen::handle_event(const drivers::ButtonEvent& event) {
    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        ctx_.config.temp_unit = (ctx_.config.temp_unit == domain::TempUnit::Celsius)
                                    ? domain::TempUnit::Fahrenheit
                                    : domain::TempUnit::Celsius;
        ctx_.settings.save_and_apply(true);
        ctx_.sound.play_ui_confirm(event.timestamp_us);
        return ScreenAction::Consumed;
    }
    return ScreenAction::None;
}

void TempScreen::render(ui::Canvas& canvas, bool) const {
    const bool is_f = (ctx_.config.temp_unit == domain::TempUnit::Fahrenheit);
    canvas.set_indicator(is_f ? ui::StatusIndicator::Fahrenheit : ui::StatusIndicator::Celsius, true);

    float temp_c = 0.0f;
    if (!ctx_.clock.get_temperature_c(temp_c)) {
        canvas.text(3, 0, is_f ? "--F" : "--C");
        return;
    }

    char buf[10]{};
    const int x = domain::format_temperature_display(temp_c, ctx_.config.temp_unit, buf, sizeof(buf));
    canvas.text(x, 0, buf);
}

}  // namespace apps
