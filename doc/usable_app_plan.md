# Pico Clock Green --- Usable Application & Feature Implementation Plan

**Status:** Implementation Plan\
**Source requirements:** [doc/usable_app.md](usable_app.md)\
**Base architecture:** [doc/pico_clock_green_architecture.md](pico_clock_green_architecture.md)

------------------------------------------------------------------------

## 1. Objectives

Evolve the working Milestone 0--6 prototype into a polished, daily-usable firmware with:

1.  **Consistent 3-button navigation semantics** (`Back/Cancel`, `Next`, `Select/Save`) across all screens and editing flows.
2.  **Six top-level screens/apps** in a carousel (`Clock`, `Alarm`, `Date`, `Temperature`, `Temperature History`, `Settings`).
3.  **Rich system settings** persisted in flash (`Button sounds`, `Hourly bell`, `Brightness` Auto/10%..100%, `Night mode` window, `Temperature unit` C/F, `Alarm volume`, `Alarm sound`, `Time format` 12h/24h).
4.  **Night Mode** (screen blanked during scheduled window or forced override; button press wakes display to 10% brightness temporarily; button sounds muted).
5.  **PWM Buzzer Volume & Melodies** (multiple selectable alarm patterns/melodies and PWM duty-cycle volume control on `GP14` / `PWM7_A`, plus hourly chime).
6.  **Temperature History Service** (hourly average ring buffer rendered as a bar-chart histogram across the 22 × 7 viewport).
7.  **MikroTik-style USB Serial CLI (`TTY interface`)** supporting hierarchical commands, tab/prefix help, `export`/`import`, interactive button simulation (`1/2/3`, `!/!/#`, `q`), and live sensor monitor (`watch`).

------------------------------------------------------------------------

## 2. Unified Button Semantics & Physical Mapping

From top to bottom on the right edge of the Waveshare Pico-Clock-Green enclosure, the three physical buttons (`K0` / `SET_FUNCTION` on `GP2`, `K1` / `UP` on `GP17`, `K2` / `DOWN` on `GP15`) map to logical roles:

  -------------------------------------------------------------------------------
  Position   Logical Button   Physical GPIO   Short Press (`Click` / `Repeat`)   Long Press (`LongPress`)
  ---------- ---------------- --------------- ---------------------------------- ------------------------------------------------
  Top        **Button 1:      `GP2` (`K0`)    Go to previous screen / item /     Cancel current edit or return immediately to
             Back / Cancel**                  decrement value                    `Clock` home screen without saving

  Middle     **Button 2:      `GP17` (`K1`)   Go to next screen / item /         *(Optional: fast repeat when held during value
             Next**                           increment value                    editing)*

  Bottom     **Button 3:      `GP15` (`K2`)   Select item / enter edit mode /    Complete current action immediately, saving
             Select / Save**                  advance to next field & save at    changes without stepping through remaining
                                              end                                fields
  -------------------------------------------------------------------------------

> [!NOTE]
> The logical-to-GPIO assignment (`kPinButtonBack = 2`, `kPinButtonNext = 17`, `kPinButtonSelect = 15`) will be centralized in `config/board_pico_clock_green.hpp` so physical orientation can be adjusted in one place if the board is mounted differently.

### 2.1 Navigation State Rules

-   **Top-level Screen Carousel (Viewing Mode):**
    -   `Next (Click)` $\rightarrow$ advance to next top-level screen (`Clock` $\rightarrow$ `Alarm` $\rightarrow$ `Date` $\rightarrow$ `Temperature` $\rightarrow$ `TempHistory` $\rightarrow$ `Settings` $\rightarrow$ `Clock`).
    -   `Back (Click)` $\rightarrow$ go to previous top-level screen.
    -   `Back (LongPress)` $\rightarrow$ jump directly back to `Clock`.
    -   `Select (Click)` $\rightarrow$ enter the active screen's edit/submenu flow (`Clock` $\rightarrow$ edit time; `Alarm` $\rightarrow$ edit alarm; `Date` $\rightarrow$ edit date; `Temperature` $\rightarrow$ toggle C/F; `Settings` $\rightarrow$ enter settings list).
    -   **Idle auto-return:** Any non-`Clock` screen returns to `Clock` after 30 seconds of inactivity (15 seconds while in an edit mode, cancelling unsaved edits).
-   **Submenu / List Navigation (`Settings`):**
    -   `Next (Click)` / `Back (Click)` $\rightarrow$ next / previous setting item.
    -   `Select (Click)` $\rightarrow$ begin editing the selected setting.
    -   `Back (LongPress)` $\rightarrow$ exit `Settings` back to top-level carousel.
-   **Field Editing Mode (`Clock`, `Alarm`, `Date`, `Settings` value):**
    -   `Next (Click / Repeat)` $\rightarrow$ increment active field / next option.
    -   `Back (Click / Repeat)` $\rightarrow$ decrement active field / previous option.
    -   `Select (Click)` $\rightarrow$ advance to next field; on the final field, commit changes and exit edit mode.
    -   `Select (LongPress)` $\rightarrow$ commit changes immediately from any field and exit edit mode.
    -   `Back (LongPress)` $\rightarrow$ discard draft changes and exit edit mode.

### 2.2 Synthetic Events from TTY

`ButtonStateMachine` / `Buttons` will expose an `inject_event(const ButtonEvent& event)` queue method so the MikroTik TTY interface (`buttons press <1..3>`, `buttons longpress <1..3>`, and `buttons interactive`) injects events through the exact same pipeline as physical button presses (including waking Night Mode and dismissing alarms).

------------------------------------------------------------------------

## 3. Top-Level Screens & UI Design (22 × 7 Viewport + Indicators)

Instead of separate heavyweight `IApplication` heap objects, we can either implement a unified `MainApp` hosting the 6 screens or 6 small `IScreen` state controllers managed by `ApplicationManager`. Keeping each screen in its own small class/module under `src/apps/` keeps code modular and testable.

### 3.1 `Clock` Screen (Default Home)
-   **View:** Displays `HH:MM` in 24-hour mode or `HH:MM` + `AM`/`PM` left status indicator (`x = 0..1, y = 4`) in 12-hour mode, with 1 Hz blinking colon.
-   **Indicators:**
    -   Top row (`y = 0`): active weekday (`Mon`..`Sun`).
    -   Left column (`x = 0..1`): `Alarm` (`y = 1`) when alarm is enabled, `HourlyChime` (`y = 6`) when hourly bell is enabled, `AutoLight` (`y = 7`) when brightness is `Auto`.
-   **Edit (`Select Click`):** Edit `Hour` $\rightarrow$ `Minute` (blinking active field). `Select Click` on `Minute` or `Select LongPress` commits to `ClockService` (resetting seconds to `00`).

### 3.2 `Alarm` Screen
-   **View:** Displays configured alarm time `HH:MM` (with `Alarm` indicator lit if enabled, or `AL:OF` / blinking indicator if disabled; alternating or showing `Alarm` indicator + `HH:MM`).
-   **Edit (`Select Click`):**
    1.  `AL:ON` / `AL:OF` (if set to `OF` and `Select Click` is pressed, saves disabled state immediately; or continues to time fields).
    2.  `Hour` (`HH:MM` with `HH` blinking).
    3.  `Minute` (`HH:MM` with `MM` blinking).
    4.  `Days` (`ALL`, `M-F`, `S-S` with weekday bar preview).
    -   Commits to `AlarmService` and persists to flash via `ConfigService`.

### 3.3 `Date` Screen
-   **View:** Displays `MM-DD` (with active weekday lit on `y = 0`).
-   **Edit (`Select Click`):**
    1.  `Year` (`20YY` with `YY` blinking).
    2.  `Month` (`MM-DD` with `MM` blinking).
    3.  `Day` (`MM-DD` with `DD` blinking, clamped to `days_in_month(year, month)`).
    -   Recomputes weekday and commits updated date to `ClockService`.

### 3.4 `Temperature` Screen
-   **View:** Displays current temperature with `0.5` or `1` degree precision (e.g., `24.5C` or `24C` / `76F`) and lights `StatusIndicator::Celsius` (`x = 1, y = 3`) or `StatusIndicator::Fahrenheit` (`x = 0, y = 3`).
-   **Action (`Select Click`):** Quick-toggles unit between `°C` and `°F` (and persists to `ConfigService`).

### 3.5 `Temperature History` Screen
-   **View:** Renders an hourly temperature histogram across the 22 × 7 main viewport (`x = 2..23, y = 1..7`):
    -   Up to **22 hourly buckets** (1 pixel column per hour, or 11 buckets × 2 columns wide with 11 hours of history; 22 columns = last 22 hours, oldest on left `x = 2`, newest on right `x = 23`).
    -   Each column's vertical bar height (`1..7` pixels, bottom-aligned at `y = 7`) is auto-scaled between `(min_temp, max_temp)` across the available history window (with a minimum span of `2.0 °C` so flat room temperatures render near mid-height `3..4 px` rather than full-scale noise).
    -   `Select Click` can briefly flash the numeric `(min..max)` range or latest bucket value before returning to the histogram.

### 3.6 `Settings` Screen
Entering `Settings` (`Select Click` from the `Settings` title screen `SE T` / `CFG`) cycles through 8 settings items using `Next` / `Back`, and `Select Click` edits the value:

  ------------------------------------------------------------------------------------
  #   Setting Item        Short Label / Display   Values & Default
  --- ------------------- ----------------------- ------------------------------------
  1   Button sounds       `BP:OF` / `BP:ON`       `Off` (default), `On`

  2   Hourly bell         `HB:OF` / `HB:ON`       `Off` (default), `On`

  3   Brightness          `BR:AU`, `BR:10`..`100` `Auto`, `10%`, `20%`, ..., `100%`
                                                  (default: `Auto` or `50%`)

  4   Night mode          `NM:OF` / `NM:ON`       `Off` (default), `On` $\rightarrow$
                                                  followed by `Start HH:MM` (default
                                                  `23:00`) and `End HH:MM` (default
                                                  `07:00`) when enabled

  5   Temperature unit    `TP: C` / `TP: F`       `C` (default), `F`

  6   Alarm volume        `VL:10` .. `VL:100`     `10%` .. `100%` in 10% steps
                                                  (default `80%`)

  7   Alarm sound         `SD: 1` .. `SD: 4`      `1: Pac-Man`, `2: Tetris`, `3: Super
                                                  Mario`, `4: Mortal Kombat` (previews
                                                  melody when cycled!)

  8   Time format         `TF:24` / `TF:12`       `24h` (default), `12h` (AM/PM)
  ------------------------------------------------------------------------------------

------------------------------------------------------------------------

## 4. New & Updated System Services

### 4.1 Extended Persistent Configuration (`ConfigCodec` & `ConfigService`)
Bump `kConfigVersion` to `2` in `src/services/config_codec.hpp` and expand `AppConfig`:

```cpp
enum class TempUnit : uint8_t { Celsius = 0, Fahrenheit = 1 };
enum class TimeFormat : uint8_t { Hour24 = 0, Hour12 = 1 };

struct NightModeConfig {
    bool enabled = false;
    uint8_t start_hour = 23;
    uint8_t start_minute = 0;
    uint8_t end_hour = 7;
    uint8_t end_minute = 0;
};

struct AppConfig {
    bool button_sound_enabled = false;       // Default: OFF
    bool hourly_chime_enabled = false;       // Default: OFF
    BrightnessMode brightness_mode = BrightnessMode::Auto;
    uint8_t brightness_percent = 50;         // 10..100 (step 10)
    NightModeConfig night_mode{};
    TempUnit temp_unit = TempUnit::Celsius;
    TimeFormat time_format = TimeFormat::Hour24;
    uint8_t alarm_volume_percent = 80;       // 10..100 (step 10)
    uint8_t alarm_melody_index = 0;          // 0..3
    Alarm alarm0{};
};
```
-   `StoredConfigRecord` remains compact (~32 bytes, padded to 256-byte flash page) and protected by IEEE CRC-32.

### 4.2 `NightModeService` (`src/services/night_mode_service.hpp/.cpp`)
Responsibilities:
-   Evaluates whether Night Mode is currently active based on:
    1.  **Force override (`OverrideMode`):** `None` (follow schedule), `ForceOn`, `ForceOff` (settable via TTY `settings nightmode switch <on|off|auto>`).
    2.  **Scheduled window:** When `config.enabled` is true and current RTC time falls within `[start, end)` (correctly handling overnight wrap such as `23:00` $\rightarrow$ `07:00` as well as same-day windows).
-   **Screen blanking & Temporary wake:**
    -   When Night Mode is active and not temporarily woken, target display brightness is `0` (display completely blanked, `OE` held inactive).
    -   On any button `Press` (when alarm is not ringing): if Night Mode is blanking the screen, **consume the first press to wake the screen** to **10% brightness** (`level = 26`) for a configurable wake timeout (e.g., `15 seconds`), resetting the wake timer on subsequent button presses so the user can view the time or navigate menus at 10% brightness, then blanking again after 15 seconds of inactivity.
-   **Silent buttons:**
    -   While Night Mode is active (even during the 10% brightness wake window), button click sounds are suppressed (`is_quiet_active() == true`).

### 4.3 `BrightnessService` Updates (`10%..100%` & Night Mode integration)
-   Support manual brightness in percentage steps `10%, 20%, ..., 100%` mapped to PWM levels (`10% -> 26`, `100% -> 255`).
-   Accept a Night Mode state query (`blanked` $\rightarrow$ `0`, `woken_dim` $\rightarrow$ `10% / 26`, `inactive` $\rightarrow$ normal `Auto` or `Manual` level).

### 4.4 `Buzzer` PWM Volume & `SoundService` Melodies + Hourly Chime
-   **PWM Buzzer Volume & Melodies (`GP14` / `PWM7_A`):**
    -   Drive `GP14` (`PWM7_A`) with hardware PWM at each note's pitch frequency (`freq_hz`, or `0` for a rest) and vary the PWM duty cycle (`1%..50%` scaled by `volume_percent`) to control acoustic loudness.
    -   *(Hardware note: if the onboard buzzer is an active self-oscillating buzzer rather than a passive piezo transducer, driving it with note frequencies via PWM still modulates the envelope/pitch harmonics, while on a passive buzzer it renders true chiptune square-wave pitches directly.)*
    -   Extend `IBuzzer` with `start_note(uint16_t freq_hz, uint8_t volume_percent)` and `stop()`.
-   **Iconic Game Theme Alarm Melodies (`0..3`, displayed as `1..4` in UI / CLI):**
    Represent each melody as a compact `constexpr` array of `NoteStep { uint16_t freq_hz; uint16_t duration_ms; }` (where `freq_hz == 0` is a rest/pause between notes):
    1.  `1: Pac-Man Theme` (`"pacman"`): Iconic opening arpeggio (`B4, B5, F#5, D#5, B5, F#5, D#5`, followed by `C5, C6, G5, E5, C6, G5, E5`, then rising turnaround).
    2.  `2: Tetris Theme (Korobeiniki)` (`"tetris"`): Classic A-section melody (`E5, B4, C5, D5, C5, B4, A4, A4, C5, E5, D5, C5, B4, C5, D5, E5, C5, A4, A4`).
    3.  `3: Super Mario Bros. Overworld Theme` (`"mario"`): Signature intro riff (`E5, E5, rest, E5, rest, C5, E5, rest, G5, rest, G4`) + main phrase.
    4.  `4: Mortal Kombat Theme (Techno Syndrome)` (`"mortalkombat"`): Driving staccato synth hook (`A4, A4, C5, A4, D5, A4, E5, D5`, `C5, C5, E5, C5, G5, C5, E5, C5`, `G4, G4, B4, G4, C5, G4, D5, C5`, `F4, F4, A4, F4, C5, F4, C5, B4`).
-   **Hourly Bell (`Chime` pattern):**
    -   In `ClockService` / `AlarmService`: when `hourly_chime_enabled` is true, Night Mode is **not** active, and the time transitions to `minute == 0, second == 0` (tracked via a deduplicated `last_chime_hour_key`), trigger `sound_service.play_hourly_chime(now_us)` (a pleasant two-note `E5 -> G5` chime).

### 4.5 `TempHistoryService` (`src/services/temp_history_service.hpp/.cpp`)
-   Samples temperature from `ClockService` periodically (e.g., once per minute).
-   Accumulates `sum_temp_c` and `sample_count` for the current `(year, month, day, hour)`.
-   When the hour rolls over (or on first valid sample), finalizes the hourly average into a 22-entry ring buffer (`std::array<HourlySample, 22>`).
-   Also provides the live in-progress average for the current hour as the rightmost column (`x = 23`) so the histogram shows data immediately after boot without waiting 60 minutes.

------------------------------------------------------------------------

## 5. MikroTik-Style TTY Interface (`src/services/tty_cli.hpp/.cpp`)

Provide a non-blocking USB CDC command-line shell polled in `main.cpp` via `getchar_timeout_us(0)`.

### 5.1 Shell UX & Line Editor
-   Prompt: `[admin@GreenClock] > ` (or context path if navigated, while supporting full path commands from root).
-   Supports Backspace/Delete, Enter (`\r` or `\n`), line echo, and `?` / `help` at any level.
-   Accepts both space-separated (`clock set time=14:30:00 format=24 hourly-bell=on`) and positional forms (`clock set 14:30:00 24 on` or `settings brightness 50`).
-   **Interactive Sub-modes** (intercept raw keystrokes before the line editor):
    1.  **`buttons interactive`:**
        -   Prints banner: `Interactive button mode: 1/2/3=Click (Back/Next/Select), !/@/#=LongPress, q=Exit`
        -   `1`, `2`, `3` $\rightarrow$ inject `Click` (and `Press`/`Release`) for `Back`, `Next`, `Select`.
        -   `!`, `@`, `#` $\rightarrow$ inject `LongPress` (and `Press`/`Release`) for `Back`, `Next`, `Select`.
        -   `q` or `Q` or `Ctrl+C` $\rightarrow$ exit back to `[admin@GreenClock] > ` prompt.
    2.  **`watch`:**
        -   Enters live monitor mode, printing a formatted status line every 1 second:
            `2026-11-29 14:30:05 | Temp: 24.25 C (75.6 F) | LDR: 1420 | Bright: 60% (Auto) | Night: OFF | Alarm: ON (07:00)`
        -   `q` or `Q` or `Ctrl+C` $\rightarrow$ exit monitor mode.

### 5.2 Command Hierarchy Specification

```text
buttons
  press <1|2|3|back|next|select>
  longpress <1|2|3|back|next|select>
  interactive

clock
  get
  set [time=HH:MM[:SS]] [format=24|12|am/pm] [hourly-bell=on|off]

alarm
  get
  set [time=HH:MM] [enabled=on|off] [sound=1..4] [days=all|weekdays|weekends]
  trigger

date
  get
  set <YYYY-MM-DD>

temperature
  get
  set <C|F>

watch

settings
  brightness [get | set <auto|10..100>]
  button-sounds [get | set <on|off>]
  sounds
    volume [get | set <10..100>]
    list
    play <1..4>
  nightmode
    get
    set [enabled=on|off] [start=HH:MM] [end=HH:MM]
    switch <on|off|auto>
  export
  import

system
  reboot
  version
  about
```

### 5.3 `settings export` / `settings import` & `system reboot`
-   **`settings export`:** Outputs a reproducible script of CLI commands that restores all current settings:
    ```text
    # GreenClock configuration export (v2)
    /clock set format=24 hourly-bell=off
    /alarm set enabled=on time=07:00 sound=1 days=all
    /temperature set C
    /settings brightness set auto
    /settings button-sounds set off
    /settings sounds volume set 80
    /settings nightmode set enabled=off start=23:00 end=07:00
    ```
-   **`settings import`:** Enters multi-line paste mode (until an empty line or `.` / `EOF`), executing each `/...` or `...` setting line and persisting once at the end.
-   **`system reboot`:** Uses RP2040 hardware watchdog (`watchdog_reboot(0, 0, 0)` from `hardware/watchdog.h`) for a clean software reset.

------------------------------------------------------------------------

## 6. Updated Source Tree

```text
greenclock/
├── config/
│   └── board_pico_clock_green.hpp       # Update logical button pin constants
├── src/
│   ├── main.cpp                         # Wire new services, screens, and TtyCli
│   ├── board/
│   │   └── board.hpp/.cpp
│   ├── drivers/
│   │   ├── button_state_machine.hpp/.cpp # Update Button enum (Back, Next, Select) + inject_event()
│   │   ├── buttons.hpp/.cpp
│   │   ├── buzzer.hpp/.cpp               # Add PWM duty-cycle volume & frequency control
│   │   ├── display_matrix.hpp/.cpp
│   │   ├── ds3231_codec.hpp/.cpp
│   │   ├── ds3231.hpp/.cpp
│   │   └── light_sensor.hpp/.cpp
│   ├── services/
│   │   ├── alarm_service.hpp/.cpp        # Add trigger_now() for TTY & melody selection
│   │   ├── brightness_service.hpp/.cpp   # 10%..100% steps + NightMode override hook
│   │   ├── clock_service.hpp/.cpp        # Hourly rollover detection for hourly bell
│   │   ├── config_codec.hpp/.cpp         # Schema v2 with all new settings
│   │   ├── config_service.hpp/.cpp
│   │   ├── night_mode_service.hpp/.cpp   # Schedule window, force switch, 10% wake on press
│   │   ├── sound_service.hpp/.cpp        # 4 alarm melodies, volume, hourly chime, mute rule
│   │   ├── temp_history_service.hpp/.cpp # 22-hour rolling average buffer
│   │   └── tty_cli.hpp/.cpp              # MikroTik-style CLI, watch, interactive, export/import
│   ├── ui/
│   │   ├── application.hpp
│   │   ├── canvas.hpp/.cpp               # Add bar/vertical line helper for histogram
│   │   └── font.hpp/.cpp
│   └── apps/
│       ├── application_manager.hpp/.cpp
│       └── clock/
│           └── clock_app.hpp/.cpp        # 6-screen carousel + consistent Back/Next/Select UX
└── tests/
    ├── test_button_state_machine.cpp
    ├── test_datetime.cpp
    ├── test_alarm_matching.cpp
    ├── test_brightness_and_config.cpp
    ├── test_night_mode_and_history.cpp   # New host unit tests for NightMode & TempHistory
    └── test_tty_cli.cpp                  # New host unit tests for CLI parser & export/import
```

------------------------------------------------------------------------

## 7. Phased Implementation Milestones

Build and verify incrementally so the firmware remains flashable and all host unit tests pass after every step.

### Phase 1 --- Button Remapping & Core Configuration v2
1.  Update `Button` enum (`Back`, `Next`, `Select`) and pin mapping in `board_pico_clock_green.hpp` (`Back = GP2`, `Next = GP17`, `Select = GP15`).
2.  Add `inject_event()` to `ButtonStateMachine` / `Buttons` for simulated button presses.
3.  Upgrade `AppConfig` and `ConfigCodec` to schema v2 (button sounds default OFF, hourly bell default OFF, brightness `Auto`/`10%..100%`, night mode config, temp unit `C`/`F`, time format `24`/`12`, alarm volume `10%..100%`, alarm melody `1..4`).
4.  Update `tests/test_button_state_machine.cpp` and `tests/test_brightness_and_config.cpp`.

### Phase 2 --- Sound Melodies, Volume, Night Mode & Temp History Services
1.  Upgrade `Buzzer` (`GP14` / `PWM7_A`) to support PWM frequency and duty-cycle volume scaling (`10%..100%`).
2.  Upgrade `SoundService` with 4 selectable alarm melodies, an hourly chime sound, volume setting, and button-sound mute when disabled or in Night Mode.
3.  Add `AlarmService::trigger_now(uint64_t now_us)` for manual alarm triggering and hourly chime evaluation.
4.  Implement `NightModeService` (schedule evaluation across midnight, `ForceOn`/`ForceOff`/`Auto` override, screen blanking `0%`, temporary `10%` wake on button click, button sound suppression).
5.  Implement `TempHistoryService` (hourly average accumulation and 22-column ring buffer).
6.  Add `tests/test_night_mode_and_history.cpp` and verify on host.

### Phase 3 --- 6-Screen UI Carousel & Settings Flows
1.  Extend `Canvas` with vertical bar drawing (`vline` / `fill_rect`) and 12-hour `AM`/`PM` formatting helpers.
2.  Refactor `ClockApp` (or screen controllers) to implement the 6-screen top-level carousel (`Clock` $\leftrightarrow$ `Alarm` $\leftrightarrow$ `Date` $\leftrightarrow$ `Temperature` $\leftrightarrow$ `TempHistory` $\leftrightarrow$ `Settings`) using the unified `Back/Cancel`, `Next`, `Select/Save` semantics:
    -   `Clock`: 12h/24h display + time editing (`Hour` $\rightarrow$ `Minute`).
    -   `Alarm`: alarm time/status view + editing (`On/Off` $\rightarrow$ `Hour` $\rightarrow$ `Minute` $\rightarrow$ `Days`).
    -   `Date`: `MM-DD` view + date editing (`Year` $\rightarrow$ `Month` $\rightarrow$ `Day`).
    -   `Temperature`: `°C` / `°F` display + quick unit toggle.
    -   `TempHistory`: 22-column auto-scaled bar histogram over the 22 × 7 viewport.
    -   `Settings`: 8-item submenu (`Button sounds`, `Hourly bell`, `Brightness`, `Night mode` + start/end, `Temp unit`, `Alarm volume`, `Alarm sound` with live preview, `Time format`).

### Phase 4 --- MikroTik-Style TTY Interface
1.  Implement `TtyCli` (`src/services/tty_cli.hpp/.cpp`) with non-blocking line reading, command tree dispatch (`buttons`, `clock`, `alarm`, `date`, `temperature`, `watch`, `settings`, `system`), `export`/`import`, `interactive` button mode, and `watch` live monitor mode.
2.  Link `hardware_watchdog` for `system reboot`.
3.  Add `tests/test_tty_cli.cpp` to verify command parsing, state mutations, and `export`/`import` round-trip on the host.
4.  Build final `pico_clock_green.uf2` and verify on device.
