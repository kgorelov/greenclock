#pragma once

#include "apps/screen.hpp"
#include "domain/app_config.hpp"
#include "ui/field_editor.hpp"

namespace apps {

class AlarmScreen final : public IScreen {
public:
    explicit AlarmScreen(ScreenContext& ctx);

    void on_enter(uint64_t now_us) override;
    bool is_editing() const override { return editor_.active(); }
    void cancel_edit() override { editor_.stop(); }
    ScreenAction handle_event(const drivers::ButtonEvent& event) override;
    void render(ui::Canvas& canvas, bool blink_visible) const override;

private:
    class AlarmEditSequence final : public ui::IFieldSequence {
    public:
        explicit AlarmEditSequence(ScreenContext& ctx) : ctx_(ctx) {}
        void load_from_alarm();
        uint8_t field_count() const override { return draft_.enabled ? 4 : 1; }
        void adjust_field(uint8_t field_idx, int delta, uint64_t now_us) override;
        void render_field(ui::Canvas& canvas, uint8_t field_idx, bool blink_visible) const override;
        void commit() override;

    private:
        ScreenContext& ctx_;
        domain::Alarm draft_{};
    };

    ScreenContext& ctx_;
    AlarmEditSequence sequence_;
    ui::FieldEditor editor_;
};

}  // namespace apps
