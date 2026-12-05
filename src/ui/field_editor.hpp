#pragma once

#include <cstdint>

#include "drivers/button_state_machine.hpp"
#include "services/sound/sound_service.hpp"
#include "ui/canvas.hpp"

namespace ui {

/**
 * Parameterized multi-field edit sequence driven by FieldEditor.
 * Dynamic field_count() allows conditional steps (e.g., skipping time fields
 * when an Alarm or Night Mode toggle is set to OFF).
 */
class IFieldSequence {
public:
    virtual uint8_t field_count() const = 0;
    virtual void adjust_field(uint8_t field_idx, int delta, uint64_t now_us) = 0;
    virtual void render_field(Canvas& canvas, uint8_t field_idx, bool blink_visible) const = 0;
    virtual void commit() = 0;
    virtual void cancel() {}
    virtual ~IFieldSequence() = default;
};

enum class EditResult : uint8_t {
    InProgress = 0,
    Committed = 1,
    Cancelled = 2,
};

/**
 * Reusable Back/Next/Select multi-field editor state machine:
 * - Back LongPress: cancel & reject
 * - Select LongPress: commit immediately & confirm
 * - Select Click: advance to next field, or commit & confirm at final field
 * - Next / Back (Click or Repeat): adjust current field by +1 / -1
 */
class FieldEditor {
public:
    void start(IFieldSequence& sequence);
    void stop();

    bool active() const { return sequence_ != nullptr; }
    uint8_t field_index() const { return field_idx_; }

    EditResult handle_event(const drivers::ButtonEvent& event, services::SoundService& sound);
    void render(Canvas& canvas, bool blink_visible) const;

private:
    IFieldSequence* sequence_ = nullptr;
    uint8_t field_idx_ = 0;
};

}  // namespace ui
