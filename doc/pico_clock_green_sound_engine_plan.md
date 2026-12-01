# Pico Clock Green --- Sound Engine Implementation Plan

**Status:** Implementation Plan
**Design baseline:** [doc/pico_clock_green_sound_engine.md](pico_clock_green_sound_engine.md)
**System architecture:** [doc/pico_clock_green_architecture.md](pico_clock_green_architecture.md)
**Target:** Waveshare Pico-Clock-Green (RP2040, C++17 cooperative runtime, onboard buzzer on `GP14` / `PWM7_A`)

------------------------------------------------------------------------

## 1. Diagnosis & Design Review

### 1.1 Why Current Sounds Are Unpleasant and Unnatural

Reviewing the current implementation (`src/drivers/buzzer.cpp`, `src/services/sound_service.cpp`, `src/main.cpp`, and `todo.org`) against `doc/pico_clock_green_sound_engine.md` reveals four concrete causes of harsh, unnatural audio:

1. **Wide-range chiptune melodies on a narrow-band transducer:**
   `SoundService` currently plays 32--79-step game melodies (`pacman`, `tetris`, `mario`, `mortalkombat`) spanning **392 Hz (`G4`) to 2093 Hz (`C7`)** --- nearly 2.5 octaves. Small PCB piezo buzzers have a high-Q mechanical resonance near **~2.4 kHz**; notes far from resonance sound thin, raspy, and wildly uneven in loudness, while square-wave harmonics near resonance jump out harshly.
2. **Drive-circuit threshold & active-vs-passive ambiguity (`todo.org`: *"Volume less than 70%: Can't hear at all"*):**
   `Buzzer::start_note()` maps `100%` volume to `50%` PWM duty cycle (`level = (top / 2) * volume / 100`), so `< 70%` volume produces `< 35%` duty cycle, where acoustic output completely disappears on the real board. Two physical mechanisms explain both this dead zone and the unnatural timbre:
   - **Case A (Passive piezo behind a single-ended transistor switch + bleed resistor):** Narrow duty cycles (`< 35%`) fail to transfer enough charge across the piezo capacitance, and wide-range square waves excite harsh overtones.
   - **Case B (Active self-oscillating ~2.4 kHz piezo buzzer, as noted in `doc/pico_clock_green_architecture.md` §5.4):** Applying `400--2000 Hz` PWM chops the internal oscillator's supply rail, creating metallic heterodyne beating ("unnatural" pitch modulation), and `< 35%` duty drops average supply voltage below the internal oscillator's startup threshold (`~1.2 V`), causing total silence.
   Running a 10-second `DC vs. PWM` check in Milestone 2 resolves this definitively on the target board before locking in pattern parameters.
3. **Mid-cycle PWM counter resets & coarse fixed clock divider:**
   `Buzzer::start_note()` calls `pwm_set_counter(pwm_slice_, 0)` on every parameter change (`src/drivers/buzzer.cpp:62`). During pitch sweeps or envelope updates, resetting `PWM_CTR` truncates the active cycle and injects audible clicks/buzzing. In addition, `kBuzzerPwmClkDiv = 100` hardcodes a `125 MHz` clock assumption and limits `wrap` near `2.4 kHz` to `~520` counts (`~4.6 Hz` step granularity).
4. **Indiscriminate UI button beep:**
   `src/main.cpp:178` fires a raw `2000 Hz`, `25 ms` square-wave beep on every `ButtonEventType::Press` before `ClockApp` processes the event --- producing the exact same intrusive beep whether navigating, adjusting numbers, confirming, or cancelling.

### 1.2 Adapting the Design Doc to GreenClock's Codebase

| Design Doc Concept | GreenClock Reality | Adaptation Decision |
|---|---|---|
| `update(uint32_t now_ms)` via `to_ms_since_boot()` | All services and `main.cpp` use `uint64_t now_us = time_us_64()` and `process(uint64_t now_us)`. | Use `process(uint64_t now_us)` across `SoundEngine` and `SoundService` for codebase consistency and sub-millisecond sweep/gate precision, while keeping `SoundSegment` tables human-readable in `uint16_t` milliseconds (`duration_ms`, `attack_ms`, `release_ms`). |
| Cooperative loop cadence | `main.cpp:217` executes `__wfi()`, woken reliably every **1 ms (1 kHz)** by `DisplayMatrix`'s `-1 ms` hardware repeating timer ISR (`src/drivers/display_matrix.cpp:15`). | `SoundEngine::process(now_us)` naturally runs at **1 kHz** without adding any new timer ISR. Linear pitch sweeps and envelopes step cleanly every `1 ms`. |
| RP2040 shared PWM slice check (§6) | `GP14` (`kPinBuzzer`) is **PWM Slice 7, Channel A (`PWM7_A`)**. `GP15` (`kPinButtonSelect`) shares Slice 7 (`PWM7_B`) as a `GPIO_FUNC_SIO` input. `DisplayMatrix` `OE` (`GP13`) uses **Slice 6 (`PWM6_B`)**. | Slice 7 has **zero PWM conflict** as long as `GP15` stays on `GPIO_FUNC_SIO`. `PwmPiezoDriver` exclusively owns Slice 7. |
| One-shot `SoundPattern` & 2 priorities (`Ui`, `Alarm`) | Firmware also requires **looping alarms** (up to 60 s until dismissed), **Hourly Chime**, **Settings/CLI live preview**, **Night Mode quiet policy**, and **persisted `alarm_melody_index` (`0..3`) + `alarm_volume_percent` (`10..100`)**. | Support `loop` playback in `SoundEngine` and 4 explicit priorities (`Ui < Chime < Preview < Alarm`). Keep 4 selectable alarm slots (`0..3`) so `ConfigCodec` v2, `ClockApp` (`SD: 1..4`), and `/settings export` remain 100% compatible. |
| Standalone diagnostic test app (§9) | Firmware already includes a non-blocking USB CDC shell (`TtyCli` in `src/services/tty_cli.cpp`). | Embed Milestone 2 characterisation commands directly under `/settings/sounds` (`diag dc`, `diag tone`, `diag burst`, `diag sweep`, `diag env`, `diag suite`) for live interactive tuning over USB serial without throwaway test builds. |
| Host unit test suite (`tests/`) | Host C++17 tests compile `src/services/*.cpp` directly with `g++` (no Pico SDK headers in service headers/sources). | Keep `IPiezoDriver` and everything under `src/services/sound/` 100% free of Pico SDK headers; isolate `hardware/pwm.h`, `hardware/gpio.h`, and `hardware/clocks.h` strictly inside `src/drivers/pwm_piezo_driver.cpp`. |

------------------------------------------------------------------------

## 2. Adapted Architecture & Source Layout

### 2.1 Layered Data Flow

```mermaid
flowchart TD
    UI["ClockApp / main.cpp<br/>(Semantic UI events)"] --> SS["services::SoundService<br/>(Policy: mute, Night Mode, volume, 4 alarm slots)"]
    AL["services::AlarmService<br/>(Alarm ring / dismiss & Hourly Chime)"] --> SS
    CLI["services::TtyCli<br/>(/settings/sounds & diag bench)"] --> SS
    SS --> SE["services::SoundEngine<br/>(Non-blocking segment state machine,<br/>priority rules, linear sweep & envelope)"]
    SE --> DRV["drivers::IPiezoDriver<br/>(Mockable hardware boundary)"]
    DRV --> PWM["drivers::PwmPiezoDriver<br/>(RP2040 PWM7_A / GP14)"]
```

### 2.2 Target File Layout

Replace `src/drivers/buzzer.{hpp,cpp}` and `src/services/sound_service.{hpp,cpp}` with a clean split matching §11 of the design doc:

```text
src/
  drivers/
    pwm_piezo_driver.hpp        # IPiezoDriver interface + PwmPiezoDriver declaration (no SDK headers)
    pwm_piezo_driver.cpp        # RP2040 PWM7_A + SIO implementation using clock_get_hz(clk_sys)

  services/
    sound/
      sound_types.hpp           # SegmentType, SoundSegment, SoundPriority, SoundPattern, EnvelopeMode
      sound_engine.hpp          # Non-blocking segment player, sweep & envelope math, priority/looping
      sound_engine.cpp
      sound_patterns.hpp        # Built-in UI motifs, hourly chime, and 4 acoustic alarm patterns
      sound_patterns.cpp
      sound_service.hpp         # App-facing policy API (UI cues, chime, preview, alarm, diag hooks)
      sound_service.cpp

tests/
  test_sound_engine.cpp         # New thorough host tests for sweeps, envelopes, priorities, wrap/lags
  test_alarm_matching.cpp       # Updated to use IPiezoDriver mock & new SoundService API
  test_tty_cli.cpp              # Updated for new pattern names & /settings/sounds diag commands
```

> [!NOTE]
> Keeping a thin forwarding include or updating the 4 include sites (`src/main.cpp`, `src/services/alarm_service.hpp`, `src/services/tty_cli.hpp`, `src/apps/clock/clock_app.hpp`) takes less than 10 lines of diff and keeps the dependency graph completely explicit.

------------------------------------------------------------------------

## 3. Detailed Component Specifications

### 3.1 `IPiezoDriver` & `PwmPiezoDriver` (`src/drivers/pwm_piezo_driver.hpp/.cpp`)

```cpp
namespace drivers {

class IPiezoDriver {
public:
    virtual void set_tone(uint32_t frequency_hz, uint8_t duty_percent) = 0;
    virtual void silence() = 0;
    virtual ~IPiezoDriver() = default;
};

class PwmPiezoDriver final : public IPiezoDriver {
public:
    void init();
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent) override;
    void silence() override;
    bool is_active() const { return active_; }

private:
    uint32_t pwm_slice_ = 0;
    uint32_t pwm_channel_ = 0;
    bool active_ = false;
    uint32_t last_freq_hz_ = 0;
    uint8_t last_duty_percent_ = 0;
};

}  // namespace drivers
```

**Driver implementation requirements:**

1. **Dynamic system clock & high-resolution divider calculation:**
   - Query `const uint32_t sys_hz = clock_get_hz(clk_sys);` (`hardware/clocks.h`) instead of hardcoding `125 MHz`.
   - Validate `frequency_hz` against sane acoustic/carrier bounds (`200 Hz <= frequency_hz <= 50'000 Hz`); call `silence()` if `frequency_hz == 0` or `duty_percent == 0`.
   - Compute minimal integer (or `8.4` fractional, `pwm_set_clkdiv_int_frac`) divider so `wrap` stays near the upper half of 16-bit range (`16384..65535`):
     - At `sys_hz = 125 MHz` and `frequency_hz = 2400 Hz`, `div = 1` gives `wrap = 52082` (**`0.046 Hz` frequency resolution** and >520 steps per 1% duty cycle!).
     - For lower frequencies (`< 1908 Hz` at `125 MHz`), compute `div = (sys_hz / (frequency_hz * 65536u)) + 1u` so `wrap` never overflows `65535`.
2. **Full `0..100%` duty support (including pure DC diagnostic mode):**
   - Unlike the old `Buzzer` driver (which halved duty to `0..50%`), `duty_percent` directly expresses electrical duty cycle (`1..100%`).
   - When `duty_percent >= 100`, drive `GP14` steady HIGH via `GPIO_FUNC_SIO` (`gpio_put(kPinBuzzer, 1)`), enabling clean active-buzzer DC testing or DC-gated bursts if Milestone 2 shows an internal oscillator on `GP14`.
3. **Glitch-free updates (no mid-cycle counter reset):**
   - Return immediately if `active_ && frequency_hz == last_freq_hz_ && duty_percent == last_duty_percent_`.
   - When transitioning from `silence()` (`!active_`), zero the counter (`pwm_set_counter(pwm_slice_, 0)`), set divider/wrap/level, enable PWM, and switch `GP14` to `GPIO_FUNC_PWM`.
   - When already `active_`, **do not reset `PWM_CTR`**; write `pwm_set_clkdiv`, `pwm_set_wrap`, and `pwm_set_chan_level` directly so the RP2040 PWM hardware latches `TOP` and `CC` glitch-free at the next counter wrap.
4. **Guaranteed silent idle state:**
   - `silence()` sets compare level `0`, disables the PWM slice (`pwm_set_enabled(pwm_slice_, false)`), switches `GP14` back to `GPIO_FUNC_SIO`, and drives `gpio_put(kPinBuzzer, 0)` so no leakage or floating state can occur.

### 3.2 Sound Data Model (`src/services/sound/sound_types.hpp`)

```cpp
namespace services {

enum class SegmentType : uint8_t {
    Tone = 0,
    Silence = 1,
};

enum class SoundPriority : uint8_t {
    None = 0,
    Ui = 1,       // Button ticks, navigation, confirm/reject cues
    Chime = 2,    // Hourly bell
    Preview = 3,  // Settings live preview & CLI play/diagnostic tests
    Alarm = 4,    // Active alarm (highest priority)
};

enum class EnvelopeMode : uint8_t {
    None = 0,        // Constant segment duty_percent
    DutyRamp = 1,    // Map linear [0..1] envelope to calibrated [min_duty..target_duty]
    BurstGate = 2,   // Modulate short micro-gates during attack/release
};

struct SoundSegment {
    SegmentType type = SegmentType::Silence;
    uint16_t frequency_start_hz = 0;
    uint16_t frequency_end_hz = 0;   // Equal to frequency_start_hz for constant pitch
    uint16_t duration_ms = 0;
    uint16_t attack_ms = 0;
    uint16_t release_ms = 0;
    uint8_t duty_percent = 50;       // Nominal duty cycle for this segment (1..100)
};

struct SoundPattern {
    const SoundSegment* segments = nullptr;
    uint8_t segment_count = 0;
    SoundPriority priority = SoundPriority::Ui;
    bool allow_same_priority_replace = true;
};

}  // namespace services
```

- All built-in `SoundPattern` instances reside in `constexpr` flash (`rodata`) tables in `sound_patterns.cpp`.
- For runtime CLI diagnostic commands (`diag tone`, `diag burst`, `diag sweep`), `SoundService` holds a small fixed scratch buffer (`std::array<SoundSegment, 16> diag_segments_`) whose lifetime is owned by `SoundService` until playback ends or is replaced --- zero heap allocation.

### 3.3 Non-Blocking `SoundEngine` (`src/services/sound/sound_engine.hpp/.cpp`)

Responsibilities:
1. **Priority & replacement enforcement:**
   - Reject incoming `request(pattern, loop, volume_scale, now_us)` if `active_` and `pattern.priority < current_priority_`.
   - If `pattern.priority == current_priority_` and `!pattern.allow_same_priority_replace`, ignore the new request (used by `UiTick` so rapid button chatter never restarts a tick mid-pulse, while `UiConfirm` / `UiReject` set `allow_same_priority_replace = true` so they cleanly supersede a tick).
   - Higher-priority requests always preempt lower-priority playback immediately.
2. **Bounded cooperative progression (`process(uint64_t now_us)`):**
   - Advance segments using unsigned microsecond elapsed arithmetic (`uint64_t elapsed_us = now_us - segment_start_us_`).
   - Loop at most `kMaxSegmentTransitionsPerUpdate = 8` when catching up from a delayed event loop tick (e.g., after a flash config write). If `segment_index_` reaches `segment_count`:
     - If `!loop_`, call `stop()` (which invokes `driver_.silence()`) and return.
     - If `loop_`, wrap `segment_index_ = 0` (guarding against degenerate zero-duration patterns by stopping if total pattern duration is `0`).
3. **Linear pitch sweep interpolation:**
   - For `SegmentType::Tone` with `duration_us > 0`:
     ```cpp
     // Interpolate cleanly in int32_t / int64_t without overflow:
     const int32_t df = static_cast<int32_t>(seg.frequency_end_hz) -
                        static_cast<int32_t>(seg.frequency_start_hz);
     const uint32_t freq_hz = static_cast<uint32_t>(
         static_cast<int32_t>(seg.frequency_start_hz) +
         static_cast<int32_t>((static_cast<int64_t>(df) * static_cast<int64_t>(elapsed_us)) /
                              static_cast<int64_t>(duration_us)));
     ```
4. **Isolated Envelope & Calibrated Loudness Mapper:**
   - Compute normalized envelope `env_q8` (`0..256` fixed-point, avoiding floating-point division in the 1 kHz loop):
     - Attack (`attack_us > 0 && elapsed_us < attack_us`): `env_q8 = (elapsed_us * 256) / attack_us`
     - Release (`release_us > 0 && remaining_us < release_us`): `env_q8 = (remaining_us * 256) / release_us`
     - Sustain: `env_q8 = 256`
     - Clamp if `attack_ms + release_ms > duration_ms` by taking `std::min(attack_q8, release_q8)`.
   - Pass `(seg.duty_percent, volume_percent_, env_q8, elapsed_us)` through a single replaceable helper `compute_drive_duty(...)`:
     - Maps user volume (`10%..100%`) onto the empirically audible duty range `[kMinAudibleDutyPct .. seg.duty_percent]` measured in Milestone 2 (fixing the `< 70%` silent bug in `todo.org`!).
     - Applies `EnvelopeMode` (`None`, `DutyRamp`, or `BurstGate`) so Milestone 4 acoustic experiments only touch this one function.

### 3.4 `SoundService` Policy Layer (`src/services/sound/sound_service.hpp/.cpp`)

`SoundService` wraps `SoundEngine` and implements GreenClock's application policies:

```cpp
class SoundService {
public:
    static constexpr size_t kAlarmPatternCount = 4;
    static constexpr size_t kMelodyCount = kAlarmPatternCount;  // Alias for CLI/UI compatibility

    explicit SoundService(drivers::IPiezoDriver& driver);

    // Settings
    void set_volume_percent(uint8_t percent);      // 10..100
    uint8_t volume_percent() const;
    void set_alarm_melody(uint8_t index);          // 0..3
    uint8_t alarm_melody() const;
    static const char* melody_name(uint8_t index); // "gentle", "classic", "chime", "urgent"

    // Semantic UI feedback (caller or service checks button_sound_enabled & quiet mode)
    void play_ui_tick(uint64_t now_us);
    void play_ui_navigate(uint64_t now_us);
    void play_ui_confirm(uint64_t now_us);
    void play_ui_reject(uint64_t now_us);
    void play_click(uint64_t now_us) { play_ui_tick(now_us); }

    // System & Alarm sounds
    void play_hourly_chime(uint64_t now_us);
    void play_melody_preview(uint8_t index, uint64_t now_us);
    void play_alarm(uint64_t now_us);
    void stop_alarm();
    void stop_all();

    // Milestone 2 & 4 diagnostic hooks (Preview priority)
    void diag_dc(uint16_t duration_ms, uint64_t now_us);
    void diag_tone(uint16_t freq_hz, uint8_t duty_percent, uint16_t duration_ms, uint64_t now_us);
    void diag_burst(uint16_t freq_hz, uint8_t duty_percent, uint16_t on_ms, uint16_t off_ms,
                    uint8_t count, uint64_t now_us);
    void diag_sweep(uint16_t start_hz, uint16_t end_hz, uint8_t duty_percent,
                    uint16_t duration_ms, uint64_t now_us);
    void set_envelope_mode(EnvelopeMode mode);
    EnvelopeMode envelope_mode() const;

    void process(uint64_t now_us);
    SoundPriority active_priority() const;
    bool is_playing() const;
};
```

### 3.5 Initial Acoustic Pattern Catalog (`src/services/sound/sound_patterns.cpp`)

All provisional frequencies below sit near the nominal `2.0--2.5 kHz` piezo sweet band and **will be tuned with real-board values in Milestone 2 & 5**:

1. **UI Feedback Patterns (`SoundPriority::Ui`, subtle & brief, quiet duty):**
   - **`UiTick`** (`allow_same_priority_replace = false`): Single `6 ms` micro-pulse at `2200 Hz` (low duty) --- crisp tactile click for value `+/-` and key repeat without sounding like a beep.
   - **`UiNavigate`** (`allow_same_priority_replace = false`): `8 ms` pulse at `2100 Hz` --- clean screen/menu step cue.
   - **`UiConfirm`** (`allow_same_priority_replace = true`): Rising two-step motif (`2050 Hz` `22 ms` $\rightarrow$ `18 ms` silence $\rightarrow$ `2450 Hz` `32 ms` with `8 ms` release).
   - **`UiReject`** (`allow_same_priority_replace = true`): Soft descending motif (`2350 Hz` `25 ms` $\rightarrow$ `20 ms` silence $\rightarrow$ `1900 Hz` `35 ms` with `10 ms` release).
2. **Hourly Chime (`SoundPriority::Chime`):**
   - Two gentle resonant bell pulses (`2000 Hz` `55 ms` with `8 ms` attack / `20 ms` release $\rightarrow$ `65 ms` silence $\rightarrow$ `2400 Hz` `85 ms` with `8 ms` attack / `35 ms` release).
3. **Alarm Patterns (`SoundPriority::Alarm`, looped by `play_alarm()`, played once/twice by `play_melody_preview()`):**
   Every alarm avoids starting with a long continuous blast and ends with an explicit breathing pause (`600--900 ms` silence) before repeating:
   - **`1: gentle` ("Gentle Double-Beep"):** Braun-inspired calm bedside double pulse (`45 ms` tone @ `2200 Hz`, `75 ms` silence, `55 ms` tone @ `2200 Hz`, `850 ms` silence; soft attack/release).
   - **`2: classic` ("Classic Quad-Pulse"):** Crisp 4-burst group (`55 ms` on / `65 ms` off $\times$ 4 @ `2400 Hz`, followed by `650 ms` silence).
   - **`3: chime` ("Rising Chirp"):** Musical two-step resonant sweep (`1950` $\rightarrow$ `2200 Hz` `65 ms`, `70 ms` silence, `2200` $\rightarrow$ `2480 Hz` `80 ms`, `750 ms` silence).
   - **`4: urgent` ("Brisk Duo-Tone"):** High-visibility alternating resonant pair (`2250 Hz` `70 ms`, `45 ms` gap, `2500 Hz` `70 ms`, `45 ms` gap $\times$ 2, then `450 ms` silence) for heavy sleepers.

> [!IMPORTANT]
> If Milestone 2 reveals an **active self-oscillating buzzer** on `GP14` (where frequency is fixed by hardware), the exact same `SoundEngine` and `SoundSegment` architecture still delivers vastly better sound: patterns switch to `duty_percent = 100` (or calibrated ultrasonic carrier PWM above `25 kHz` for clean volume/envelope control) and differentiate `gentle`, `classic`, `chime` (syncopated rhythm), and `urgent` purely through crisp, ring-down-aware burst rhythms and micro-click UI ticks (`2--4 ms`), completely eliminating PWM-chopped oscillator distortion!

### 3.6 UI & CLI Integration (`main.cpp`, `ClockApp`, `TtyCli`)

1. **Semantic UI cues (`src/main.cpp` & `src/apps/clock/clock_app.cpp`):**
   - Add `set_ui_sounds_enabled(bool)` / quiet-mode gating on `SoundService` (or pass a `ui_sound_allowed` flag into `SoundService` each loop tick in `main.cpp`: `sound_service.set_ui_muted(!app_config.button_sound_enabled || night_mode_service.is_quiet_active())`).
   - Remove the indiscriminate `Press` beep from `src/main.cpp:176-179`. Instead, emit semantic sounds inside `ClockApp` (while keeping alarm-dismiss and night-mode-wake silent, exactly as today!):
     - Carousel / Settings list `Next` or `Back` (`Click`): `play_ui_navigate(now_us)`
     - Value increment / decrement (`Click` or `Repeat`): `play_ui_tick(now_us)` (except when editing `AlarmSound`, which already plays `play_melody_preview()`, and `AlarmVolume`, which plays a volume-scaled `play_ui_confirm(now_us)` sample!)
     - Enter edit / advance field (`Select Click` mid-flow): `play_ui_tick(now_us)`
     - Commit edit (`Select Click` on final field or `Select LongPress`): `play_ui_confirm(now_us)`
     - Cancel edit (`Back LongPress`): `play_ui_reject(now_us)`
2. **TTY CLI Diagnostic & Sound Updates (`src/services/tty_cli.cpp`):**
   - Update `kValuesSound` autocomplete list to `{"1", "2", "3", "4", "gentle", "classic", "chime", "urgent"}` (still accepting `1..4` so existing `/settings export` configs import cleanly).
   - Add commands in `/settings/sounds`:
     - `stop` --- immediately silences active preview/diagnostic sound.
     - `diag dc <ms>` --- steady DC high pulse (`100%` duty) on `GP14`.
     - `diag tone <freq_hz> <duty_pct> <ms>` --- constant tone test.
     - `diag burst <freq_hz> <duty_pct> <on_ms> <off_ms> <count>` --- burst/ring-down test.
     - `diag sweep <start_hz> <end_hz> <duty_pct> <ms>` --- linear sweep test.
     - `diag env <none|duty|burst>` --- switch live `EnvelopeMode` for A/B listening comparisons!
     - `diag suite <freq|duty|burst|move>` --- plays multi-step comparison sequences from §9 of the design doc with printed serial annotations.

------------------------------------------------------------------------

## 4. Hardware Characterisation Protocol (Milestone 2 Playbook)

Once Milestones 1--3 are flashed, connect over USB serial (`tio /dev/ttyACM0`), navigate to `/settings/sounds`, and run these five structured listening tests on the physical Pico-Clock-Green:

1. **Test 0 --- Active vs. Passive Transducer Check (`10 seconds`):**
   - Run `diag dc 150` vs `diag tone 2400 50 150`.
   - *Interpretation:* If `diag dc 150` emits only a faint click at start/end, `GP14` drives a **passive piezo** (proceed with audio-frequency PWM). If `diag dc 150` emits a loud steady ~2.4 kHz tone, `GP14` drives an **active buzzer** (test `diag tone 32000 <duty> 150` ultrasonic PWM for smooth volume control without heterodyne beating!).
2. **Test 1 --- Resonant Frequency Scan (§9.1):**
   - Run `diag suite freq` (plays `80 ms` bursts separated by `400 ms` silence at `1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000 Hz` at `50%` duty).
   - Record: *(a)* peak loudness frequency (`f_peak`), *(b)* cleanest/warmest UI frequency (`f_warm`, often slightly below `f_peak` where harshness drops), and *(c)* usable pitch interval (`[f_low .. f_high]`) where loudness stays balanced.
3. **Test 2 --- Duty-Cycle & Audible Floor Calibration (§9.2 + `todo.org` fix):**
   - At `f_peak` and `f_warm`, run `diag suite duty` (`50%, 40%, 30%, 25%, 20%, 15%, 10%, 5%` --- plus `60%, 75%, 90%` if active/single-ended).
   - Record the **minimum reliably audible duty (`duty_floor`)** and **sweet-spot maximum duty (`duty_ceiling`)**, then set `SoundEngine`'s volume lookup table so `volume = 10%` maps just above `duty_floor` and `volume = 100%` maps to `duty_ceiling`.
4. **Test 3 --- Mechanical Ring-Down & Burst Timing (§9.3):**
   - Run `diag suite burst` (`20/40 ms`, `40/80 ms`, `80/120 ms` at `f_peak`), plus ultra-short ticks (`diag tone <f_warm> <duty> 2`, `4`, `6`, `10` ms).
   - Choose minimum crisp gap `off_ms` where consecutive bursts sound distinct rather than smeared by mechanical ring-down, and shortest pleasant `UiTick` duration.
5. **Test 4 --- Pitch Movement & Envelope A/B Comparison (§7 & §9.4):**
   - Run `diag suite move` (constant pitch, upward sweep, downward sweep, nearby two-tone alternation).
   - Toggle `diag env none`, `diag env duty`, and `diag env burst` while playing `play 1`..`play 4` to keep only the envelope mechanism that genuinely softens attack/release clicks without adding buzz.

Record findings in a brief table in `doc/pico_clock_green_sound_engine.md` (or `doc/sound_characterisation_notes.md`) and lock final constants in `sound_patterns.cpp`.

------------------------------------------------------------------------

## 5. Phased Implementation Milestones

### Milestone 1 --- `PwmPiezoDriver` & Slice Ownership
1. Create `src/drivers/pwm_piezo_driver.hpp` (`IPiezoDriver`, `PwmPiezoDriver`) and `src/drivers/pwm_piezo_driver.cpp`.
2. Implement `clock_get_hz(clk_sys)` dynamic divider/wrap computation, `0..100%` duty support (with `100%` SIO HIGH passthrough), glitch-free double-buffered updates while active, and guaranteed `GPIO_FUNC_SIO` LOW in `silence()`.
3. Document `PWM7_A` (`GP14`) / `GP15` (`GPIO_FUNC_SIO` input) slice non-interference in `pwm_piezo_driver.cpp` and `config/board_pico_clock_green.hpp` (updating misleading comment on line 44 once characterised).

### Milestone 2 --- Core Non-Blocking `SoundEngine` & Host Unit Tests
1. Create `src/services/sound/sound_types.hpp` and `src/services/sound/sound_engine.{hpp,cpp}`.
2. Implement non-blocking `process(uint64_t now_us)`, bounded multi-segment catch-up, looping support, priority/replacement policy, linear frequency sweeps, and guaranteed `silence()` on completion, `stop()`, and error paths.
3. Add `tests/test_sound_engine.cpp` verifying:
   - Constant tones, explicit `Silence` segments, and multi-segment progression.
   - Linear upward and downward frequency sweep interpolation accuracy.
   - Priority preemption (`Alarm` overrides `Preview`/`Chime`/`Ui`; `Ui` dropped during `Alarm`; `UiTick` vs `UiConfirm` same-priority rule).
   - Looping vs one-shot completion and guaranteed `silence()` on `stop()`.
   - Delayed event-loop catch-up (e.g., `50 ms` jump advancing across multiple short segments safely).

> [!TIP]
> Implementing the core `SoundEngine` alongside the interactive CLI diagnostics (combining Design Doc Milestones 2 & 3 before physical listening tests) lets `TtyCli`'s `diag` commands run through the exact same non-blocking `SoundEngine` state machine rather than writing temporary blocking test loops.

### Milestone 3 --- Interactive `TtyCli` Diagnostic Mode & Hardware Characterisation
1. Create `src/services/sound/sound_service.{hpp,cpp}` and provisional `src/services/sound/sound_patterns.{hpp,cpp}`.
2. Wire `PwmPiezoDriver`, `SoundService`, `AlarmService`, `ClockApp`, `TtyCli`, and `CMakeLists.txt` (removing legacy `src/drivers/buzzer.{hpp,cpp}` and `src/services/sound_service.{hpp,cpp}`).
3. Add `/settings/sounds` diagnostic commands (`stop`, `diag dc`, `diag tone`, `diag burst`, `diag sweep`, `diag env`, `diag suite`) in `src/services/tty_cli.cpp`.
4. Flash firmware and execute the **Section 4 Hardware Characterisation Protocol** on the real board.

### Milestone 4 --- Envelope & Calibrated Volume Mapping
1. Implement `EnvelopeMode::DutyRamp` and `EnvelopeMode::BurstGate` inside `SoundEngine`'s isolated drive-mapping function.
2. Calibrate the `10%..100%` volume curve using Milestone 3's measured `[duty_floor .. duty_ceiling]` so every step from `V 10` to `V 100` is distinctly audible and smooth (resolving `todo.org`'s `< 70%` dead-zone bug).
3. A/B test envelope modes on hardware; retain the cleaner mechanism as default and remove/disable any mode that introduces audible artifacts.

### Milestone 5 --- Final Pattern Tuning & Semantic UI Integration
1. Tune `UiTick`, `UiNavigate`, `UiConfirm`, `UiReject`, `HourlyChime`, and the 4 alarm patterns (`gentle`, `classic`, `chime`, `urgent`) in `sound_patterns.cpp` using the measured resonant sweet spot and ring-down timings.
2. Replace the generic `Press` click in `src/main.cpp` with semantic UI feedback hooks in `ClockApp` (respecting `button_sound_enabled` and `night_mode_service.is_quiet_active()`).
3. Update `tests/test_alarm_matching.cpp` and `tests/test_tty_cli.cpp`; run all host unit tests and build `build/pico_clock_green.uf2` with `-Wall -Wextra -Wpedantic` clean.
4. Verify on hardware that display scanning (`125 Hz`), DS3231 I2C reads, button responsiveness, and Night Mode transitions remain rock-solid during continuous alarm playback.

------------------------------------------------------------------------

## 6. Acceptance Criteria & Deferred Scope

### 6.1 Acceptance Criteria
- Zero `sleep_ms()` or busy-waits anywhere in driver, engine, or service; `process(now_us)` executes in bounded O(1) time.
- `GP14` is guaranteed LOW (`GPIO_FUNC_SIO`) whenever idle, finished, or cancelled.
- Volume `10%..100%` produces audible, monotonically increasing perceived loudness across all 10 steps (`V 10`..`V 100`).
- UI sounds (`Tick`, `Navigate`, `Confirm`, `Reject`) are subtle, crisp, muted in Night Mode or when `button-sounds=off`, and never interrupt alarms or chimes.
- All 4 alarm patterns (`gentle`, `classic`, `chime`, `urgent`) use rhythmic bursts with clean silence gaps in the board's pleasant acoustic band --- sounding natural, distinct, and non-harsh.
- All host unit tests (`tests/test_*.cpp`) and the Pico SDK firmware build pass with zero warnings.

### 6.2 Explicitly Deferred
- Multi-voice polyphony / arpeggiation (previously tried in `9a4bda5` and confirmed harsh on this piezo).
- Arbitrary PCM/sampled audio playback, DMA waveform tables, or external DAC/amp hardware.
- Complex MML/MIDI music sequencers.
