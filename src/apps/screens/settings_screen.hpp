#pragma once

#include <cstdint>

#include "apps/screen.hpp"
#include "domain/app_config.hpp"
#include "ui/field_editor.hpp"

namespace apps {

class SettingsScreen final : public IScreen {
public:
    explicit SettingsScreen(ScreenContext& ctx);

    void on_enter(uint64_t now_us) override;
    bool is_editing() const override { return mode_ != Mode::Title; }
    bool wants_blink() const override { return mode_ == Mode::Edit; }
    void cancel_edit() override;
    ScreenAction handle_event(const drivers::ButtonEvent& event) override;
    void render(ui::Canvas& canvas, bool blink_visible) const override;

private:
    enum class Mode : uint8_t {
        Title = 0,
        List = 1,
        Edit = 2,
    };

    class SettingEditSequence final : public ui::IFieldSequence {
    public:
        explicit SettingEditSequence(ScreenContext& ctx) : ctx_(ctx) {}
        void start(uint8_t setting_idx);
        uint8_t field_count() const override;
        void adjust_field(uint8_t field_idx, int delta, uint64_t now_us) override;
        void render_field(ui::Canvas& canvas, uint8_t field_idx, bool blink_visible) const override;
        void commit() override;
        void cancel() override;

    private:
        ScreenContext& ctx_;
        uint8_t setting_idx_ = 0;
        domain::AppConfig draft_{};
    };

    ScreenAction handle_title_event(const drivers::ButtonEvent& event);
    ScreenAction handle_list_event(const drivers::ButtonEvent& event);
    ScreenAction handle_edit_event(const drivers::ButtonEvent& event);

    ScreenContext& ctx_;
    Mode mode_ = Mode::Title;
    uint8_t setting_idx_ = 0;
    SettingEditSequence sequence_;
    ui::FieldEditor editor_;
};

}  // namespace apps
