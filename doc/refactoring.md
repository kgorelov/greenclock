# GreenClock Firmware Refactoring Plan

**Target:** Waveshare Pico-Clock-Green (RP2040, C++17, Pico SDK)
**Scope:** Full-firmware structural simplification, reduction of cyclomatic/cognitive complexity, elimination of deeply nested conditionals, and improved testability.

---

## 1. Executive Summary & Goals

The firmware is functionally rich—supporting a 6-screen LED matrix UI, multi-track MIDI chiptune synthesis, LDR auto-brightness, scheduled Night Mode, flash persistence, and a MikroTik-style serial CLI—and already has a solid cooperative non-blocking runtime. However, organic feature growth has concentrated **43% of the entire firmware source** into two monolithic files (`src/services/tty_cli.cpp` at 1,874 lines and `src/apps/clock/clock_app.cpp` at 1,098 lines), introduced deeply nested conditional ladders, and duplicated state/gesture logic across `main.cpp`, services, UI, and CLI.

### Refactoring Objectives
1. **Eliminate deep nesting:** Flatten multi-level `if / else if / switch` pyramids into guard clauses, explicit state machines, and data-driven dispatch tables (targeting max nesting depth <= 2 in business logic and max function length <= 50 lines).
2. **Decompose "God classes":** Break `TtyCli`, `ClockApp`, `MidiPlayer`, and `main()` into small, single-responsibility modules (~80–250 LOC each).
3. **Establish single sources of truth:** Centralize configuration-to-service synchronization, button gesture interception (wake/alarm swallowing), CLI field schemas, and domain formatting/parsing.
4. **Preserve embedded & behavioral guarantees:**
   - **Zero heap allocations** (`new`, `malloc`, `std::vector`, `std::string`, `std::function` remain banned in firmware runtime; use `std::string_view`, `std::array`, fixed buffers, and `constexpr` tables).
   - **100% backward compatibility** with the v2 flash `StoredConfigRecord` binary layout, physical button UX, 1 kHz matrix scan IRQ timing, piezo drive curves, and CLI command/export syntax.
5. **Strengthen host testability:** Replace linker symbol-shadowing hacks in `tests/` with clean hardware interfaces (`IRtc`, `IConfigStore`) and a repeatable host `ctest` workflow so every refactoring step is verified automatically.

---

## 2. Current Codebase Diagnosis (Complexity Hotspots)

### 2.1 Quantitative Concentration

| File | Lines | Primary Issues |
| :--- | ---: | :--- |
| `src/services/tty_cli.cpp` (+ `.hpp`) | 2,016 | 5 distinct responsibilities in one class; 350+ lines of nested `if (dir) { if (field) }` ladders disconnected from `kFields` metadata; 205-line `handle_tab_completion()`. |
| `src/apps/clock/clock_app.cpp` (+ `.hpp`) | 1,260 | Single `IApplication` owning 6 screens, 6 modes, 5 field enums, 4 near-identical edit event handlers, 8-way setting switches, and 10 manual `last_rendered_*` dirty flags. |
| `src/services/sound/midi_player.cpp` (+ `.hpp`) | 671 | Combines SMF binary parsing, polyphonic voice stealing (3-pass loop), monophonic chiptune arpeggiator/multiplexer (inline sort + time-slicing), and recursive loop restart. |
| `src/services/sound/synth_patch.cpp` (+ `.hpp`) | 549 | 15-parameter positional struct initializers; duplicates LFO/envelope/shimmer math already present in `sound_engine.cpp`. |
| `src/services/sound/sound_engine.cpp` (+ `.hpp`) | 376 | Branches between MIDI and segment engines in `process()`; duplicates triangle LFO, pitch scoop, and duty ramp math. |
| `src/main.cpp` | 243 | Mixes hardware bring-up, triplicated config wiring, nested ternary night-state mapping, and bitmask button-swallowing state machines. |
| `src/services/alarm_service.cpp` (+ `.hpp`) | 276 | Couples pure time/alarm scheduling with a 3-bitmask UI button gesture state machine (`button_gesture_mask_`, `button_action_done_mask_`, `button_release_seen_mask_`). |

### 2.2 Specific Architectural & Nesting Smells

1. **Schema-Disconnected CLI Dispatch (`src/services/tty_cli.cpp`):**
   - `kFields` (lines 108–137) already declares `{dir, name, writable, values, value_count}`, yet `print_field_value()` (lines 1143–1271), `set_field_value()` (lines 1355–1557), `execute_set()` positional fallbacks (lines 1316–1347), and `cmd_export()` (lines 1762–1789) re-implement parallel 2- and 3-level `if (dir == ...) { if (eq_ci(field, ...)) }` chains.
   - Adding a single setting (e.g., colon `blink` on/off) currently requires coordinated edits in **12+ places across 5 files**.
   - `handle_tab_completion()` (lines 679–884) manually re-parses the command line, walks directories, and nests 5 levels deep to guess whether the cursor is completing a directory, command, field, `set` value, or `diag` subcommand.

2. **Monolithic UI & Duplicated Edit Wizards (`src/apps/clock/clock_app.cpp`):**
   - `ApplicationManager` was designed to switch `ui::IApplication` instances, but `ClockApp` absorbs all 6 screens internally, reducing `ApplicationManager` to a 30-line pass-through.
   - `handle_edit_time_event`, `handle_edit_alarm_event`, `handle_edit_date_event`, and `handle_edit_setting_event` duplicate the exact same 5-gesture wizard skeleton (`Back LongPress` = cancel, `Select LongPress` = commit, `Select Click` = next field or commit, `Next/Back Click|Repeat` = `adjust(+1/-1)`).
   - Multi-field settings (`SettingItem::NightMode` in `handle_edit_setting_event` lines 370–395 and `render_edit_setting` lines 805–828) nest field-state `if/else` ladders inside `switch (setting_item_)` blocks.
   - **Subtle dirty-tracking bug + complexity (`process()` lines 413–473):** `ClockApp` tracks 10 `last_rendered_*` variables checked in a 9-clause boolean expression, but `last_rendered_second_` and `last_rendered_minute_` are only updated inside `render_clock_view()`. Whenever any other screen (`Date`, `Temperature`, `Alarm`, `Settings`) is active in `Mode::View`, `dt.second != last_rendered_second_` evaluates `true` on **every single main-loop iteration**, re-rendering continuously.

3. **Duplicated, Order-Sensitive Button Swallowing (`src/main.cpp` & `src/services/alarm_service.cpp`):**
   - Both Night Mode wake (`main.cpp` lines 181–196) and Alarm dismissal/snooze (`alarm_service.cpp` lines 132–189) attempt to consume an entire physical button gesture starting at `Press` so trailing `LongPress`, `Repeat`, `Release`, and `Click` events do not leak into the active UI screen.
   - Hardware `ButtonStateMachine` emits `Press -> Release -> Click`, whereas `TtyCli::inject_button_sequence()` (`tty_cli.cpp` lines 1839–1842) injects `Press -> Click -> Release`. Because of this discrepancy, `AlarmService` maintains three bitmasks across 58 lines of nested branches, while `main.cpp`'s 2-bitmask filter leaks `Release` events when triggered from CLI button injection.

4. **Triplicated Config Synchronization (`main.cpp`, `clock_app.cpp`, `tty_cli.cpp`):**
   - Applying `AppConfig` to services is copy-pasted in `main.cpp` (lines 98–110), `ClockApp::apply_config_to_services()` (lines 1087–1096), and `TtyCli::apply_and_save()` (lines 1845–1857)—with subtle drift (`TtyCli::apply_and_save` omits `sound.set_ui_muted(...)`, relying on `main.cpp` line 170 polling `set_ui_muted` every loop tick).
   - `main.cpp` also duplicates a nested ternary expression twice (lines 110–114 and 215–219) to translate `NightModeService` booleans into `NightBrightnessState`.

5. **Dual Synth Math & Embedded Diagnostics (`src/services/sound/`):**
   - Pitch scoop, triangle-wave vibrato LFO, PWM duty shimmer, and linear envelope ramps are implemented twice: once for `SoundSegment` patterns in `sound_engine.cpp` and once for MIDI patches in `synth_patch.cpp`.
   - `SoundService` embeds 120+ lines of bench-testing diagnostics (`diag_dc`, `diag_tone`, `diag_burst`, `diag_sweep`, `diag_suite`, `diag_segments_[16]`) alongside core UI/alarm playback.

6. **Cross-Cutting Boilerplate & Test Seam Workarounds:**
   - String helpers (`eq_ci`), Celsius/Fahrenheit conversion (4 copies), and weekday mask presets (`0x7F`, `0x1F`, `0x60`) are duplicated across layers.
   - `ConfigService` and `Ds3231` lack abstract interfaces (`IConfigStore`, `IRtc`), forcing `tests/test_tty_cli.cpp` (lines 19–47) to redefine `Ds3231` and `ConfigService` methods via fragile ODR symbol shadowing.

---

## 3. Target Architecture & Module Layout

### 3.1 Layered Dependency Flow

```mermaid
flowchart TD
    Main["src/main.cpp (~55 LOC)"] --> Runtime["app::SystemRuntime & SettingsCoordinator"]
    Runtime --> InputRouter["app::InputRouter (Gesture Ownership Filter)"]
    Runtime --> ScreenRouter["apps::ScreenRouter + Focused Screens"]
    Runtime --> Cli["cli::TtyCli (Editor + Parser + Schema Tree)"]
    Runtime --> Services["services::* (Clock, Alarm, Brightness, NightMode, TempHistory, Sound, Config)"]
    ScreenRouter --> Ui["ui::Canvas, Font, FieldEditor"]
    Cli --> Services
    ScreenRouter --> Services
    Services --> Domain["domain::* (Types, Formatting, Parsers, Math)"]
    Services --> Hal["Interfaces: IRtc, ILightSensor, IPiezoDriver, IConfigStore, ITtyIo"]
    Hal --> Drivers["drivers::* & board::* (RP2040 Hardware Implementations)"]
```

### 3.2 Proposed Directory Structure

```text
src/
  main.cpp                          # Hardware instantiation + cooperative loop calling runtime.tick()
  board/
    board.hpp / board.cpp           # Early GPIO safe state & boot banner (no duplicate driver pin init)
  domain/                           # Pure C++17 types & zero-allocation helpers (100% host-testable)
    time_types.hpp / .cpp           # DateTime (+ operator==), TimeFormat, 12h/24h formatting, weekday masks
    temperature.hpp                 # TempUnit, C<->F conversion, display/CLI formatting helpers
    app_config.hpp / .cpp           # AppConfig, Alarm, NightModeConfig (+ operator==, is_valid())
    string_utils.hpp / .cpp         # std::string_view eq_ci, starts_with_ci, trim, parse_bool/int/hhmm/date
    math_utils.hpp                  # wrap_range, clamp, linear_ramp, triangle_lfo
  drivers/                          # Thin RP2040 hardware adapters implementing pure interfaces
    interfaces/
      i_rtc.hpp
      i_light_sensor.hpp
      i_piezo_driver.hpp
      i_config_store.hpp
      i_tty_io.hpp
    ds3231_codec.hpp / .cpp
    ds3231.hpp / .cpp               # Implements IRtc
    button_state_machine.hpp / .cpp
    buttons.hpp / .cpp
    display_matrix.hpp / .cpp
    light_sensor.hpp / .cpp         # Implements ILightSensor
    pwm_piezo_driver.hpp / .cpp     # Implements IPiezoDriver
    flash_config_store.hpp / .cpp   # Implements IConfigStore via flash_safe_execute
  services/
    clock_service.hpp / .cpp        # Depends on IRtc
    alarm_service.hpp / .cpp        # Pure AlarmState {Idle, Ringing, Snoozed} machine (zero button bitmasks)
    brightness_service.hpp / .cpp
    night_mode_service.hpp / .cpp   # Owns NightBrightnessState calculation directly
    temp_history_service.hpp / .cpp
    config_codec.hpp / .cpp
    config_service.hpp / .cpp       # Depends on IConfigStore; uses AppConfig::operator==
    settings_coordinator.hpp / .cpp # Single source of truth applying AppConfig -> all services
    sound/
      sound_types.hpp
      modulation.hpp / .cpp         # Shared envelope, pitch scoop, & triangle LFO math
      synth_patch.hpp / .cpp        # Named patch builder helpers + evaluation
      smf_reader.hpp / .cpp         # Stateless MThd/MTrk/VLQ binary event decoder
      voice_pool.hpp / .cpp         # Polyphonic slot allocation + chiptune bass/lead arpeggiator
      midi_player.hpp / .cpp        # Thin tick-to-time sequencer orchestrating SmfReader + VoicePool
      sound_engine.hpp / .cpp
      sound_patterns.hpp / .cpp
      sound_service.hpp / .cpp      # Focused runtime audio API (~90 LOC)
      sound_diagnostics.hpp / .cpp  # Extracted hardware bench-test patterns & suites
  ui/
    canvas.hpp / .cpp
    font.hpp / .cpp
    blink_controller.hpp            # Shared blink phase & interaction reset helper
    field_editor.hpp / .cpp         # Universal Back/Next/Select multi-field edit state machine
  apps/
    screen.hpp                      # IScreen interface + shared AppContext
    screen_router.hpp / .cpp        # Screen cycling, home jump, idle timeouts, global status/alarm overlay
    clock_screen.hpp / .cpp         # Clock view + 2-field time editor
    alarm_screen.hpp / .cpp         # Alarm view + conditional 1-or-4-field alarm editor
    date_screen.hpp / .cpp          # Date view + 3-field date editor
    temp_screen.hpp / .cpp          # Current temperature (1-click C/F toggle)
    temp_history_screen.hpp / .cpp  # 22-hour histogram + temporary latest value overlay
    settings_screen.hpp / .cpp      # Table-driven settings browser & editor (SettingDescriptor[])
  cli/
    line_editor.hpp / .cpp          # ANSI/VT100 escape parser, echo, backspace, 10-line history ring
    cli_parser.hpp / .cpp           # std::string_view tokenizer & prefix resolver
    cli_schema.hpp / .cpp           # Declarative DirSpec, CmdSpec, and bound FieldDescriptor tables
    cli_completer.hpp / .cpp        # Pure context-aware Tab completion & LCP engine
    cli_modes.hpp / .cpp            # Watch, InteractiveButtons, Import, & SoundDiag handlers
    tty_cli.hpp / .cpp              # Thin ~180 LOC facade connecting ITtyIo, LineEditor, & Schema
  app/
    input_router.hpp / .cpp         # Per-button gesture ownership (Alarm > NightWake > ScreenRouter)
    system_runtime.hpp / .cpp       # Cooperative tick orchestrator invoked by main()
```

---

## 4. Key Refactoring Designs (How Nested Conditions Disappear)

### 4.1 Unified `InputRouter` (Replaces 2 Bitmask Filters & Fixes Event Order)

**Problem:** `main.cpp` and `AlarmService::handle_button_event()` both track per-button bitmasks to swallow multi-event button gestures (`Press`, `LongPress`, `Repeat`, `Release`, `Click`).

**Solution:**
1. Fix `TtyCli::inject_button_sequence()` so simulated short presses emit `Press -> Release -> Click` and long presses emit `Press -> LongPress -> Release`, matching `ButtonStateMachine` hardware order identically.
2. Introduce `app::InputRouter` with an explicit per-button `GestureOwner` array (`std::array<GestureOwner, 3>` where `GestureOwner` is `Ui`, `Alarm`, or `NightWake`):
   - **Decision happens strictly once on `ButtonEventType::Press`:**
     - If `alarm.is_ringing()` -> owner becomes `GestureOwner::Alarm` (and wakes Night Mode display without consuming a second press).
     - Else if `night_mode.wake_on_button(now_us)` -> owner becomes `GestureOwner::NightWake`.
     - Else -> owner becomes `GestureOwner::Ui`.
   - **Routing for all events of that button (`Press`, `Repeat`, `LongPress`, `Release`, `Click`)** simply switches on `owner_[btn]`:
     - `Alarm`: `Click` calls `alarm.snooze(now_us)`; `LongPress` calls `alarm.dismiss()`; all other events are ignored.
     - `NightWake`: all events in the gesture are ignored (swallowed cleanly!).
     - `Ui`: forwarded to `screen_router.handle_event(event)`.
   - When the final event of a gesture arrives (`Click` for short press, `Release` after `LongPress`), `owner_[btn]` resets to `Ui`.

**Result:** Deletes 58 lines of 3-bitmask branching from `AlarmService` (making `AlarmService` 100% independent of `drivers/button_state_machine.hpp`) and removes all bitmask logic from `main.cpp`.

---

### 4.2 Reusable `ui::FieldEditor` & Declarative `SettingDescriptor` Table

**Problem:** `ClockApp` repeats the Back/Next/Select edit loop 4 times and switches over `SettingItem` (8 cases) in 4 separate methods, with nested `NightEditField` `if`-pyramids inside `SettingItem::NightMode`.

**Solution:**
1. **`ui::FieldEditor` helper:** Parameterized by a lightweight `IFieldSequence` interface:
   ```cpp
   class IFieldSequence {
   public:
       virtual uint8_t field_count() const = 0;  // Dynamic! e.g., 1 when Alarm/NightMode is OFF, 4/5 when ON
       virtual void adjust_field(uint8_t field_idx, int delta, uint64_t now_us) = 0;
       virtual void render_field(ui::Canvas& canvas, uint8_t field_idx, bool blink_visible) const = 0;
       virtual void commit() = 0;
       virtual void cancel() {}
       virtual ~IFieldSequence() = default;
   };
   ```
   `FieldEditor::handle_event(event, sound)` implements the entire gesture contract **once** in ~35 flat lines with early returns:
   - `Back + LongPress` -> `seq.cancel()`, `sound.play_ui_reject()`, exit editor.
   - `Select + LongPress` -> `seq.commit()`, `sound.play_ui_confirm()`, exit editor.
   - `Select + Click` -> if `field_idx + 1 < seq.field_count()`, advance `field_idx` + `play_ui_tick()`; else `seq.commit()` + `play_ui_confirm()`, exit editor.
   - `Next / Back + (Click | Repeat)` -> `seq.adjust_field(field_idx, +1 / -1, now_us)`.
   Notice how dynamic `field_count()` makes conditional multi-step editors (`Alarm`: 1 step when `OF`, 4 steps when `ON`; `NightMode`: 1 step when `OF`, 5 steps when `ON`) **completely automatic with zero nested `if`s**!

2. **Declarative `SettingDescriptor` table in `SettingsScreen`:**
   - Each setting (`ButtonSounds`, `HourlyBell`, `Brightness`, `NightMode`, `TempUnit`, `AlarmVolume`, `AlarmSound`, `TimeFormat`) is a small static descriptor (or `ISettingHandler` instance) defining `render_summary(canvas, cfg)` and `make_editor(draft_cfg)`.
   - Future `todo.org` features—such as adding a `Blink` colon setting or optional one-click boolean toggling in `SettingsScreen`—require adding a single ~15-line descriptor entry (`is_boolean_toggle = true`) without touching any switch statements.

3. **Framebuffer-Diff Dirty Rendering (Fixes Non-Clock Redraw Bug):**
   - Because the entire 24x8 matrix state (including indicators, weekdays, and flash LEDs) fits in `DisplayMatrix::Framebuffer` (`std::array<uint32_t, 8>` = **32 bytes**), `Canvas` can render into a 32-byte `FrameBuffer` on UI ticks (e.g., on button events + 20 Hz timer) and `DisplayMatrix` only disables IRQs / updates `front_buffer_` when `new_frame != front_buffer_`.
   - This **deletes all 10 `last_rendered_*` member variables** and the 9-condition `if (...) dirty_ = true;` block in `ClockApp::process()`, while fixing the continuous-redraw bug on non-Clock screens.

---

### 4.3 Data-Driven CLI Schema (`cli::FieldDescriptor`)

**Problem:** `TtyCli` separates metadata (`kFields`) from behavior (`print_field_value`, `set_field_value`, `execute_set`, `cmd_export`), resulting in 450+ lines of string-matching `if / else if` chains.

**Solution:**
Bind formatting and parsing callbacks directly into `constexpr` descriptor tables using `std::string_view`:

```cpp
struct FieldDescriptor {
    DirId dir;
    std::string_view name;
    bool writable;
    bool exportable;
    bool default_positional;  // Enables 'date set 2026-12-04' or 'temperature set F'
    Span<const std::string_view> completions;
    void (*format)(const CliState& state, OutputBuffer& out);
    CliError (*parse_and_set)(CliMutationContext& ctx, std::string_view value);
};
```

**How this transforms `TtyCli`:**
- **`execute_get(dir, args)` (~20 lines):** Resolves either all fields in `dir` or a single `resolve_field(dir, args[0])`, calling `field->format(state, out)`. Zero per-directory or per-field `if` chains.
- **`execute_set(dir, args)` (~35 lines):** Iterates `field[=value]` pairs (or falls back to the directory's `default_positional` field when a bare value is supplied), calls `field->parse_and_set(ctx, val)`, commits RTC updates if `ctx.rtc_dirty`, and calls `settings_coordinator.apply_and_save(persist)`.
- **`cmd_export()` (~20 lines):** Iterates directories and prints `/path set field1=val1 field2=val2` for every field with `exportable == true` using the exact same `field->format()` function. `export` and `set` can never go out of sync!
- **`CliCompleter` (~90 lines):** Pure function taking `(cwd, line_view)` that walks path tokens using `resolve_entry()` and inspects `CommandSpec::completion_kind` (instead of hardcoded `eq_ci(cmd, "press")`, `eq_ci(cmd, "play")`, `eq_ci(cmd, "diag")` branches).
- **`LineEditor` (~120 lines):** Standalone VT100 line buffer + history ring buffer, testable in isolation without instantiating any clock services.

---

### 4.4 `SettingsCoordinator` & `AlarmService` State Cleanup

1. **`SettingsCoordinator`:**
   - Centralizes `apply(const AppConfig&)` and `save_and_apply(const AppConfig&, bool persist)` in one 25-line class shared by `SystemRuntime` (at boot), `ScreenRouter` (on UI save/cancel/preview), and `TtyCli` (on `set`/`import`).
   - Computes `sound.set_ui_muted(!cfg.button_sound_enabled || night_mode.is_quiet_active())` reactively when config or `NightModeService` state changes, rather than polling every main-loop iteration.

2. **`NightModeService::brightness_state()`:**
   - Adds `NightBrightnessState brightness_state() const` directly on `NightModeService`, removing the duplicated nested ternary expressions in `main.cpp`.

3. **`AlarmService` Explicit `AlarmState`:**
   - Replaces `bool ringing_` + `bool snoozed_` (which allow impossible `{ringing=true, snoozed=true}` states and require `!ringing_` guards) with:
     ```cpp
     enum class AlarmState : uint8_t { Idle, Ringing, Snoozed };
     ```
   - `process()` becomes three flat, sequential helpers: `update_active_state(now_us)`, `check_scheduled_alarms(*current_time, now_us)`, and `check_hourly_chime(*current_time, now_us, suppress_chime)`.

---

### 4.5 Sound Subsystem Deduplication & `MidiPlayer` Split

1. **Shared `sound::modulation` module (`modulation.hpp / .cpp`):**
   - Extracts pure Q8/permille helpers: `triangle_wave_signed(elapsed_us, period_ms, depth)`, `linear_interp(start, end, elapsed, duration)`, and `adsr_envelope_q8(...)`.
   - Reused by both `SoundEngine` (segment synthesis) and `SynthPatch` (MIDI voice synthesis), removing 4 duplicate LFO/ramp implementations.
2. **Named `SynthPatch` builders (`synth_patch.cpp`):**
   - Replaces 15-argument positional brace initializers with readable `constexpr` factory functions (`make_pulse_patch(...)`, `make_sweep_drum(...)`, `make_noise_drum(...)`) with named parameter structs.
3. **Decompose `MidiPlayer` (577 LOC) into three focused units:**
   - `SmfReader` (~140 LOC): Validates `MThd`/`MTrk` chunks, decodes VLQs, and yields typed `MidiEvent` structs (`NoteOn`, `NoteOff`, `ControlChange`, `ProgramChange`, `PitchBend`, `Tempo`, `EndOfTrack`). Zero voice or synth state.
   - `VoicePool` (~180 LOC): Manages the 8 `ActiveVoice` slots with flat helper methods (`find_matching_voice`, `find_free_voice`, `find_stealable_voice`, `pick_drum_voice`, `pick_arpeggiated_lead_or_bass`, `pick_release_tail`), replacing 98-line `select_voice()` and 3-pass `trigger_note()`.
   - `MidiPlayer` (~120 LOC): Advances track cursors up to `now_us`, feeds events into `VoicePool`, handles looping via an outer `for (int pass = 0; pass < 2; ++pass)` instead of recursion, and evaluates the winning voice.
4. **Extract `SoundDiagnostics` (`sound_diagnostics.hpp / .cpp`):**
   - Moves `diag_dc`, `diag_tone`, `diag_burst`, `diag_sweep`, `diag_suite`, and `diag_segments_` out of `SoundService` into an optional helper invoked only by the CLI `sounds diag` command.

---

## 5. Phased Implementation Plan

Each phase is scoped to be **independently buildable, reviewable, and verifiable** with zero regression in firmware behavior.

### Phase 1: Host Test Infrastructure & Hardware Interfaces (Foundation)
- **Goal:** Enable fast, deterministic CMake/CTest execution on the host without linker ODR hacks before changing business logic.
- **Changes:**
  - Extract `drivers/interfaces/i_rtc.hpp` (`IRtc`) implemented by `Ds3231` and `InMemoryRtc` (for tests).
  - Extract `drivers/interfaces/i_config_store.hpp` (`IConfigStore`) implemented by `FlashConfigStore` (RP2040) and `MemoryConfigStore` (host tests).
  - Update `ClockService` to accept `IRtc&` and `ConfigService` to accept `IConfigStore&`.
  - Remove ODR symbol redefinitions of `Ds3231` and `ConfigService` from `tests/test_tty_cli.cpp`.
  - Add a host test CMake configuration (`tests/CMakeLists.txt` + `./test.sh`) compiling all existing tests with `-Wall -Wextra -Wpedantic -fsanitize=address,undefined`.
- **Verification:** `./test.sh` passes all 8 existing test suites cleanly; `./build.sh` produces `pico_clock_green.uf2`.

### Phase 2: Domain Layer & Cross-Cutting Utilities
- **Goal:** Eliminate duplicated math, string, formatting, and config comparison boilerplate.
- **Changes:**
  - Create `src/domain/math_utils.hpp` (`wrap_range`, `linear_ramp`), `src/domain/string_utils.hpp/.cpp` (`std::string_view` `eq_ci`, `starts_with_ci`, `parse_bool`, `parse_hhmm`, `parse_u16_range`), `src/domain/temperature.hpp` (C/F math & formatting), and `src/domain/time_types.hpp/.cpp` (`DateTime::operator==`, `MinuteKey`/`HourKey`, 12h/24h conversion, `WeekdayMask` presets & names).
  - Move `AppConfig`, `NightModeConfig`, and `Alarm` definitions to `src/domain/app_config.hpp` with `constexpr bool operator==` and composable `is_valid()` validators.
  - Simplify `config_codec.cpp` (`deserialize_config` delegates range checks to `AppConfig::is_valid()`) and `config_service.cpp` (replaces 17-field `configs_equal` with `cfg == last_saved_`).
  - Deduplicate initial GPIO setup between `Board::init()` and peripheral drivers (`Buttons`, `DisplayMatrix`, `PwmPiezoDriver`).
- **Verification:** Add `tests/test_domain_utils.cpp`; verify binary compatibility of `StoredConfigRecord` tests in `test_brightness_and_config.cpp`.

### Phase 3: `InputRouter`, `AlarmState`, & `SystemRuntime` (Unifying `main.cpp`)
- **Goal:** Eliminate duplicated button-swallowing bitmasks, triplicated config sync, and `main.cpp` clutter.
- **Changes:**
  - Refactor `AlarmService` to use `enum class AlarmState { Idle, Ringing, Snoozed }` and remove `handle_button_event()` + its 3 button bitmasks.
  - Add `NightModeService::brightness_state()` returning `NightBrightnessState`.
  - Implement `services::SettingsCoordinator` as the single place applying `AppConfig` to `BrightnessService`, `SoundService`, `AlarmService`, and `NightModeService`.
  - Implement `app::InputRouter` with per-button `GestureOwner` (`Alarm`, `NightWake`, `Ui`) assigned on `Press`, and align `TtyCli::inject_button_sequence` event ordering with `ButtonStateMachine`.
  - Extract `app::SystemRuntime` and reduce `src/main.cpp` to ~55 lines of hardware wiring and `runtime.tick(time_us_64())`.
- **Verification:** Add `tests/test_input_router.cpp` covering physical and CLI-injected gestures during ringing alarm, snoozed alarm, blanked night mode, woken night mode, and normal UI; run `test_alarm_matching.cpp` and `test_night_mode_and_history.cpp`.

### Phase 4: UI Decomposition (`FieldEditor`, `SettingDescriptor`, & Focused Screens)
- **Goal:** Break up the 1,260-line `ClockApp` monolith, remove repetitive edit handlers and nested switches, and fix dirty-render tracking.
- **Changes:**
  - Implement `ui::FieldEditor` (`IFieldSequence`) and framebuffer equality diffing (`FrameBuffer` comparison replacing the 10 `last_rendered_*` fields).
  - Split `ClockApp` into `ScreenRouter` + 6 focused screen classes (`ClockScreen`, `AlarmScreen`, `DateScreen`, `TempScreen`, `TempHistoryScreen`, `SettingsScreen`).
  - Implement `SettingsScreen` around a static `SettingDescriptor` table so each setting's summary rendering, live preview, and `IFieldSequence` editor are self-contained.
  - Retire `ApplicationManager` if superseded by `ScreenRouter` (or keep `ScreenRouter` implementing `IApplication`).
- **Verification:** Add `tests/test_ui_screens.cpp` testing navigation cycling, `Back LongPress` home jump, multi-field editing (`Time`, `Date`, `Alarm` ON vs OFF, `NightMode` ON vs OFF), live brightness/sound preview + cancel rollback, idle timeouts, and verifying zero redundant redraws on static screens.

### Phase 5: CLI Decomposition (`LineEditor`, `CliParser`, Bound `FieldDescriptor` Schema)
- **Goal:** Split the 2,016-line `TtyCli` monolith into small modules and replace 450+ lines of nested `if/else` ladders with table-driven dispatch.
- **Changes:**
  - Extract `cli::LineEditor` (VT100 escape handling, line editing, 10-entry history).
  - Extract `cli::CliParser` (`std::string_view` tokenizer & unambiguous prefix matcher).
  - Build `cli::cli_schema` with `FieldDescriptor` entries binding `format` and `parse_and_set` callbacks directly to each field, unifying `get`, `set`, positional shorthands, and `export`.
  - Extract `cli::CliCompleter` (table-driven Tab completion & LCP) and `cli::CliModes` (`watch`, `interactive`, `import`, and table-driven `sounds diag` subcommands).
  - Slim `TtyCli` down to a ~180-line coordinator.
- **Verification:** Existing `tests/test_tty_cli.cpp` passes unchanged, plus new unit tests `tests/test_line_editor.cpp` and `tests/test_cli_completer.cpp` verifying history, prefix matching, ambiguity errors, Tab completions, and `export` -> `import` round-tripping.

### Phase 6: Sound & MIDI Engine Modularization
- **Goal:** Deduplicate LFO/envelope math, make synth patches self-documenting, isolate diagnostics, and split `MidiPlayer`.
- **Changes:**
  - Extract `services/sound/modulation.hpp/.cpp` and reuse across `SoundEngine` and `SynthPatch`.
  - Convert `kPatches` in `synth_patch.cpp` to named builder helpers.
  - Split `MidiPlayer` into `SmfReader` (binary SMF/VLQ event parser), `VoicePool` (voice allocation, stealing, and bass/lead/chord arpeggiation), and `MidiPlayer` (non-recursive tick sequencer).
  - Move diagnostic tone/burst/sweep/suite builders from `SoundService` into `SoundDiagnostics`.
- **Verification:** Run `tests/test_sound_engine.cpp` and `tests/test_pwm_piezo_driver.cpp` plus new `tests/test_smf_reader.cpp` (including malformed/truncated MIDI edge cases).

---

## 6. Expected Outcomes & Maintainability Impact

| Metric | Current State | Target After Refactoring |
| :--- | :--- | :--- |
| Largest source file | `1,874` LOC (`tty_cli.cpp`) | `<= 250` LOC per `.cpp` file |
| Second largest source file | `1,098` LOC (`clock_app.cpp`) | Split into 7 files of `~90–180` LOC |
| Max conditional nesting depth | `5–6` levels (`tty_cli`, `clock_app`, `midi_player`) | `<= 2` levels via guard clauses & descriptor tables |
| Config-to-service sync locations | `3` diverging copies | `1` (`SettingsCoordinator`) |
| Button-swallowing state machines | `2` incompatible bitmask trackers (`main`, `AlarmService`) | `1` (`InputRouter` with per-button `GestureOwner`) |
| Files touched to add a new setting | `5` files, `12+` switch/if blocks | `3` places (`AppConfig`/codec + 1 `SettingDescriptor` + 1 `FieldDescriptor`) |
| Host test execution | Ad-hoc manual `g++` commands + ODR symbol stubs | Single `./test.sh` (`ctest`) with clean mock interfaces & ASan/UBSan |

### Payoff for Upcoming Features (`todo.org`)
Once Phases 1–5 are in place, remaining items in `todo.org` become trivial, localized changes:
- **Night mode wake key-swallowing audit:** Handled deterministically in one place (`InputRouter`) for both physical buttons and CLI button injection.
- **Colon blink on/off setting (`blink`):** Add `bool colon_blink_enabled = true;` to `AppConfig`, one boolean entry in `SettingsScreen`'s `SettingDescriptor` table, one entry in `/clock` `FieldDescriptor` table, and pass `config.colon_blink_enabled` to `ClockScreen::render()`.
- **One-click boolean setting toggle:** Toggle a single behavior rule inside `SettingsScreen` / `FieldEditor` (`if (setting.is_instant_toggle)`) instead of rewriting per-setting event handlers.
