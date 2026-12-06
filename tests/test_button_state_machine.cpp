#include <cassert>
#include <cstdio>

#include "drivers/button_state_machine.hpp"

using drivers::Button;
using drivers::ButtonConfig;
using drivers::ButtonEvent;
using drivers::ButtonEventType;
using drivers::ButtonStateMachine;

namespace {

void test_debounce_rejects_short_glitch() {
    ButtonConfig cfg;
    cfg.debounce_us = 30'000;
    cfg.long_press_us = 600'000;
    cfg.repeat_interval_us = 150'000;

    ButtonStateMachine sm(cfg);
    sm.update({false, false, false}, 0);

    // Bounce high for 10 ms then back low -> no events should be generated.
    sm.update({true, false, false}, 10'000);
    sm.update({true, false, false}, 20'000);
    sm.update({false, false, false}, 25'000);
    sm.update({false, false, false}, 60'000);

    ButtonEvent ev{};
    assert(!sm.pop_event(ev));
}

void test_short_click_emits_press_release_click() {
    ButtonConfig cfg;
    cfg.debounce_us = 30'000;
    cfg.long_press_us = 600'000;
    cfg.repeat_interval_us = 150'000;

    ButtonStateMachine sm(cfg);
    sm.update({false, false, false}, 0);
    assert(!sm.has_active_state());

    // Press Next at t=10 ms, stable by t=40 ms.
    sm.update({false, true, false}, 10'000);
    assert(sm.has_active_state());
    sm.update({false, true, false}, 39'000);
    ButtonEvent ev{};
    assert(!sm.pop_event(ev));

    sm.update({false, true, false}, 40'000);
    assert(sm.has_active_state());
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Next);
    assert(ev.type == ButtonEventType::Press);
    assert(ev.timestamp_us == 40'000);
    assert(!sm.pop_event(ev));

    // Release at t=150 ms, stable by t=180 ms.
    sm.update({false, false, false}, 150'000);
    assert(sm.has_active_state());
    sm.update({false, false, false}, 180'000);

    assert(sm.has_active_state());
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Next);
    assert(ev.type == ButtonEventType::Release);
    assert(ev.timestamp_us == 180'000);

    assert(sm.pop_event(ev));
    assert(ev.button == Button::Next);
    assert(ev.type == ButtonEventType::Click);
    assert(ev.timestamp_us == 180'000);

    assert(!sm.pop_event(ev));
    assert(!sm.has_active_state());
}

void test_long_press_and_repeat_suppress_click() {
    ButtonConfig cfg;
    cfg.debounce_us = 30'000;
    cfg.long_press_us = 600'000;
    cfg.repeat_interval_us = 150'000;

    ButtonStateMachine sm(cfg);
    sm.update({false, false, false}, 0);

    // Debounced press of Select at t=40 ms.
    sm.update({false, false, true}, 10'000);
    sm.update({false, false, true}, 40'000);

    ButtonEvent ev{};
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Select);
    assert(ev.type == ButtonEventType::Press);

    // Just before long_press_us (40 + 599 = 639 ms) -> no LongPress yet.
    sm.update({false, false, true}, 639'000);
    assert(!sm.pop_event(ev));

    // At 40 + 600 = 640 ms -> LongPress fires immediately while held.
    sm.update({false, false, true}, 640'000);
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Select);
    assert(ev.type == ButtonEventType::LongPress);
    assert(ev.timestamp_us == 640'000);

    // At 640 + 150 = 790 ms -> Repeat fires.
    sm.update({false, false, true}, 790'000);
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Select);
    assert(ev.type == ButtonEventType::Repeat);
    assert(ev.timestamp_us == 790'000);

    // Release at 850 ms, debounced at 880 ms -> Release only, NO Click.
    sm.update({false, false, false}, 850'000);
    sm.update({false, false, false}, 880'000);
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Select);
    assert(ev.type == ButtonEventType::Release);
    assert(!sm.pop_event(ev));
}

void test_held_at_boot_does_not_emit_phantom_press() {
    ButtonStateMachine sm;
    sm.update({true, false, false}, 0);
    sm.update({true, false, false}, 50'000);

    ButtonEvent ev{};
    assert(!sm.pop_event(ev));
}

void test_inject_event_queues_synthetic_event() {
    ButtonStateMachine sm;
    sm.inject_event({Button::Back, ButtonEventType::LongPress, 123'456});

    ButtonEvent ev{};
    assert(sm.pop_event(ev));
    assert(ev.button == Button::Back);
    assert(ev.type == ButtonEventType::LongPress);
    assert(ev.timestamp_us == 123'456);
    assert(!sm.pop_event(ev));
}

}  // namespace

int main() {
    test_debounce_rejects_short_glitch();
    test_short_click_emits_press_release_click();
    test_long_press_and_repeat_suppress_click();
    test_held_at_boot_does_not_emit_phantom_press();
    test_inject_event_queues_synthetic_event();

    std::printf("All button state machine tests passed.\n");
    return 0;
}
