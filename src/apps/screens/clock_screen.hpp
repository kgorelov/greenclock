#pragma once

#include "apps/screen.hpp"
#include "drivers/ds3231_codec.hpp"
#include "ui/field_editor.hpp"

namespace apps {

class ClockScreen final : public IScreen {
public:
    explicit ClockScreen(ScreenContext& ctx);

    void on_enter(uint64_t now_us) override;
    bool is_editing() const override { return editor_.active(); }
    void cancel_edit() override { editor_.stop(); }
    ScreenAction handle_event(const drivers::ButtonEvent& event) override;
    void render(ui::Canvas& canvas, bool blink_visible) const override;

private:
    class TimeEditSequence final : public ui::IFieldSequence {
    public:
        explicit TimeEditSequence(ScreenContext& ctx) : ctx_(ctx) {}
        void load_from_clock();
        uint8_t field_count() const override { return 2; }
        void adjust_field(uint8_t field_idx, int delta, uint64_t now_us) override;
        void render_field(ui::Canvas& canvas, uint8_t field_idx, bool blink_visible) const override;
        void commit() override;

    private:
        ScreenContext& ctx_;
        drivers::DateTime draft_{};
    };

    ScreenContext& ctx_;
    TimeEditSequence sequence_;
    ui::FieldEditor editor_;
};

}  // namespace apps
