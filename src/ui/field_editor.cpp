#include "ui/field_editor.hpp"

namespace ui {

void FieldEditor::start(IFieldSequence& sequence) {
    sequence_ = &sequence;
    field_idx_ = 0;
}

void FieldEditor::stop() {
    sequence_ = nullptr;
    field_idx_ = 0;
}

EditResult FieldEditor::handle_event(const drivers::ButtonEvent& event, services::SoundService& sound) {
    if (sequence_ == nullptr) {
        return EditResult::InProgress;
    }

    if (event.button == drivers::Button::Back && event.type == drivers::ButtonEventType::LongPress) {
        sequence_->cancel();
        sound.play_ui_reject(event.timestamp_us);
        stop();
        return EditResult::Cancelled;
    }

    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::LongPress) {
        sequence_->commit();
        sound.play_ui_confirm(event.timestamp_us);
        stop();
        return EditResult::Committed;
    }

    if (event.button == drivers::Button::Select && event.type == drivers::ButtonEventType::Click) {
        const uint8_t count = sequence_->field_count();
        if (field_idx_ + 1u < count) {
            ++field_idx_;
            sound.play_ui_tick(event.timestamp_us);
            return EditResult::InProgress;
        }
        sequence_->commit();
        sound.play_ui_confirm(event.timestamp_us);
        stop();
        return EditResult::Committed;
    }

    const bool click_or_repeat =
        (event.type == drivers::ButtonEventType::Click ||
         event.type == drivers::ButtonEventType::Repeat);
    if (!click_or_repeat) {
        return EditResult::InProgress;
    }

    if (event.button == drivers::Button::Next) {
        sequence_->adjust_field(field_idx_, +1, event.timestamp_us);
    } else if (event.button == drivers::Button::Back) {
        sequence_->adjust_field(field_idx_, -1, event.timestamp_us);
    }
    return EditResult::InProgress;
}

void FieldEditor::render(Canvas& canvas, bool blink_visible) const {
    if (sequence_ != nullptr) {
        sequence_->render_field(canvas, field_idx_, blink_visible);
    }
}

}  // namespace ui
