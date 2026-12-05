#pragma once

#include <cstdint>

#include "domain/time_types.hpp"
#include "ui/canvas.hpp"

namespace ui {

inline void draw_hhmm(Canvas& canvas,
                      int hour,
                      int minute,
                      domain::TimeFormat format,
                      bool show_colon,
                      bool show_hour = true,
                      bool show_minute = true) {
    int disp_hour = hour;
    if (format == domain::TimeFormat::Hour12) {
        const domain::Hour12Parts parts = domain::to_12h(hour);
        canvas.set_indicator(StatusIndicator::Am, !parts.is_pm);
        canvas.set_indicator(StatusIndicator::Pm, parts.is_pm);
        disp_hour = parts.hour;
    }

    if (show_hour) {
        canvas.number(0, 0, disp_hour, 2);
    }
    if (show_colon) {
        canvas.glyph(10, 0, ':');
    }
    if (show_minute) {
        canvas.number(13, 0, minute, 2);
    }
}

inline void draw_weekday_mask(Canvas& canvas, uint8_t mask) {
    for (int d = 1; d <= 7; ++d) {
        if (domain::weekday_mask::includes(mask, d)) {
            canvas.set_weekday(d, true);
        }
    }
}

}  // namespace ui
