# Pico Clock Green — Sound Engine Design

**Status:** Implementation starting point  
**Target:** Waveshare Pico Clock Green / RP2040 / onboard piezo on GP14  
**Firmware:** Pico SDK, C++17, cooperative event loop

## 1. Goals

Replace the basic `beep(frequency, duration)` implementation with a small, non-blocking sound engine for:

- Short UI feedback (button presses, navigation, confirmation).
- Repeating alarm patterns that avoid one long continuous tone.
- Constant tones and short frequency sweeps.
- Tone bursts separated by silence.
- A simple, experimentally tuned approximation of an amplitude envelope.
- Cancellation and priority handling.

This is not intended to turn the onboard piezo into a music speaker. The aim is to make alerts useful, recognisable and less harsh.

## 2. Hardware assumptions

- RP2040 MCU.
- Buzzer output on GP14, driven by PWM.
- Board documentation specifies a piezo buzzer with nominal resonance around **2.4 kHz**.
- Its exact frequency response, Q factor, drive circuit and acoustic ring-down have not yet been measured.

A piezo element is a narrow-band transducer, not a general-purpose loudspeaker. It may reproduce frequencies near its resonance much more efficiently than frequencies farther away.

Important caveats:

- RP2040 PWM produces a digital waveform. Changing PWM frequency does not produce a sine wave.
- Duty-cycle changes alter harmonic content and may affect perceived loudness, but are not a calibrated volume control.
- The piezo has mechanical inertia and ring-down. Short electrical pauses may not translate into equally short acoustic pauses.
- Do not assume that a digitally specified envelope will sound exactly like the corresponding envelope from a speaker.
- Keep test tones brief and at comfortable listening levels.

## 3. Architecture

Keep sound generation independent of the UI and alarm logic.

```text
UI / Alarm Service
        |
        v
   SoundService
        |
        v
   SoundEngine  <---- cooperative update(now_ms)
        |
        v
   PwmPiezoDriver
        |
        v
     GP14 / Piezo
```

### PwmPiezoDriver

Owns the GPIO and PWM configuration. It should not know about melodies, alarms or UI events.

```cpp
class PwmPiezoDriver {
public:
    void init();
    void set_tone(uint32_t frequency_hz, uint8_t duty_percent);
    void silence();
};
```

### SoundEngine

Runs the active pattern and is updated by the main event loop. It must never block.

Responsibilities:

- Track the active pattern and playback position.
- Calculate the current segment parameters.
- Start, update and stop PWM output.
- Apply priority and cancellation rules.
- Silence the output on completion.

### SoundService

Provides the application-facing API and policy:

- UI sound enable/disable.
- Alarm requests.
- Sound priority.
- Default sound settings.
- Dispatching requests to the engine.

The service must work independently of the currently displayed app.

## 4. Data model

Start with a small, explicit model. Avoid building a general-purpose synthesizer.

```cpp
enum class SegmentType : uint8_t {
    Tone,
    Silence
};

struct SoundSegment {
    SegmentType type;

    uint16_t frequency_start_hz;
    uint16_t frequency_end_hz;  // Equal to start for a constant tone.

    uint16_t duration_ms;

    uint16_t attack_ms;
    uint16_t release_ms;

    uint8_t duty_percent;
};

struct SoundPattern {
    const SoundSegment* segments;
    uint8_t segment_count;
    uint8_t priority;
};
```

A tone segment can be constant-pitch or a linear sweep. Silence is explicit rather than encoded as a special frequency, which keeps the model unambiguous.

Patterns should have static or otherwise guaranteed lifetime for the duration of playback. The engine should not take ownership of pattern memory.

## 5. Non-blocking playback

Call the engine from the existing cooperative event loop:

```cpp
while (true) {
    const uint32_t now = to_ms_since_boot(get_absolute_time());

    input_service.update(now);
    clock_service.update(now);
    alarm_service.update(now);
    sound_service.update(now);
    ui.update(now);
}
```

`update(now_ms)` must do bounded work and return quickly. Do not use `sleep_ms()` or busy-wait for a tone to finish.

Use unsigned elapsed-time arithmetic, which naturally handles 32-bit millisecond counter wraparound:

```cpp
uint32_t elapsed = now_ms - segment_start_ms;
```

When a segment ends, advance to the next one. If multiple short segments elapsed between updates, advance through them in a bounded loop. Put a reasonable maximum on transitions per update.

When playback finishes, call `silence()` and mark the engine idle. The same must happen on cancellation and error paths.

## 6. RP2040 PWM driver

Use the Pico SDK PWM API for the first implementation.

Relevant functions include:

- `gpio_set_function(pin, GPIO_FUNC_PWM)`
- `pwm_gpio_to_slice_num(pin)`
- `pwm_set_wrap(slice, wrap)`
- `pwm_set_chan_level(slice, channel, level)`
- `pwm_set_enabled(slice, true)`

Conceptually:

```text
PWM frequency = system_clock / (divider * (wrap + 1))
```

Calculate divider and wrap for the requested frequency, respecting RP2040 PWM limits. Use the actual configured system clock rather than assuming it never changes.

For a square wave, set the compare level to the desired fraction of the PWM period. Validate the requested frequency range and avoid reconfiguring PWM if the parameters have not changed.

**Important RP2040 detail:** PWM slices are shared by GPIO pairs. Check whether the other channel of the selected slice is used elsewhere before changing its frequency or wrap value. The buzzer driver should be the only code that manipulates its GPIO and PWM slice.

Verify exact API behaviour against the Pico SDK version used by the project.

## 7. Envelope: what is practical with a piezo?

A software envelope is worth experimenting with, but a passive piezo cannot be treated like a speaker connected to a DAC.

For the first version, investigate two mechanisms:

1. **Drive-level approximation:** change duty cycle or use a small set of drive settings.
2. **Burst gating:** enable and disable the tone rapidly to control average acoustic energy.

A simple linear envelope is:

```text
attack:  level = elapsed_ms / attack_ms
sustain: level = 1
release: level = remaining_ms / release_ms
```

Map this value to the selected drive mechanism. Keep that mapping behind the engine/driver boundary so it can be replaced after listening tests.

Do not assume duty cycle is a straightforward volume control. A unipolar PWM signal can have a DC component, and the actual circuit matters. Avoid extreme duty settings until tested. If the board's drive circuit does not permit a useful envelope, retain burst gating and omit the ineffective feature.

## 8. Initial sound patterns

Implement a few intentionally different patterns before adding a large collection.

### UI feedback

- **Tick:** one very short, quiet tone.
- **Navigate:** two short tones or a short pitch movement.
- **Confirm:** a brief two-part rising motif.
- **Reject:** a short descending motif.

UI sounds should be subtle and brief, not miniature alarms.

### Alarm

Use repeating groups of short tone bursts separated by silence. Avoid starting with a continuous tone.

Implement at least two patterns with different rhythms and pitch movement. Tune them on the actual board; do not assume that the nominal 2.4 kHz resonance is the best operating frequency.

## 9. Hardware characterisation

Before tuning the final patterns, add a diagnostic mode or small test application.

### Frequency test

Try short, equally timed bursts at:

- 1.8 kHz
- 2.0 kHz
- 2.2 kHz
- 2.4 kHz
- 2.6 kHz

Record which frequencies are most audible, least harsh, most consistent, and suitable for UI versus alarm sounds. The nominal resonance is only a starting point.

### Duty-cycle comparison

At one or two promising frequencies, compare a few conservative values, for example:

- 50%
- 25%
- 12.5%

Treat this as a waveform/timbre experiment, not a guaranteed loudness control. Record both perceived loudness and harshness.

### Burst timing

Compare a few on/off timings, for example:

- 20 ms on / 40 ms off
- 40 ms on / 80 ms off
- 80 ms on / 120 ms off

The best values depend on mechanical ring-down and the desired alert character.

### Frequency movement

Compare constant pitch, a short downward sweep, a short upward sweep, and alternation between two nearby frequencies. Change one variable at a time.

## 10. Priority and interruption policy

Use a small priority model from the start:

- UI feedback: low priority; discard if another sound is active.
- Alarm: high priority; may replace UI feedback.
- A lower-priority request must not interrupt a higher-priority sound.
- Define equal-priority behaviour explicitly. For the first version, replacing the current pattern is simplest.
- Provide `stop()` for explicit cancellation.
- Do not queue unlimited UI sounds; stale button ticks are worse than dropped ticks.

A minimal service API could be:

```cpp
enum class SoundPriority : uint8_t {
    Ui = 1,
    Alarm = 2
};

class SoundService {
public:
    void play_ui(const SoundPattern& pattern);
    void play_alarm(const SoundPattern& pattern);
    void stop();
    void update(uint32_t now_ms);
};
```

## 11. Suggested source layout

Adapt this to the existing project structure:

```text
src/
  drivers/
    pwm_piezo_driver.hpp
    pwm_piezo_driver.cpp

  services/
    sound/
      sound_types.hpp
      sound_engine.hpp
      sound_engine.cpp
      sound_service.hpp
      sound_service.cpp
      sound_patterns.hpp
      sound_patterns.cpp
```

Keep PWM and GPIO details in `drivers/`. Keep segment progression, timing, priorities and pattern definitions in `services/sound/`.

## 12. Implementation milestones

### Milestone 1 — Driver

- Configure GP14 for PWM.
- Implement `set_tone(frequency, duty)` and `silence()`.
- Verify reliable start and stop.
- Check PWM slice/channel ownership.

### Milestone 2 — Diagnostic mode

- Add frequency tests.
- Compare duty-cycle and burst-timing variants.
- Record observations on the actual board.
- Choose provisional settings for UI and alarm sounds.

### Milestone 3 — Non-blocking engine

- Implement segment progression using `update(now_ms)`.
- Support tone, silence and linear frequency sweep.
- Ensure completion and cancellation always silence the output.
- Test timer wraparound and delayed event-loop updates.

### Milestone 4 — Envelope experiments

- Add attack and release parameters.
- Experiment with duty mapping or burst-density modulation.
- Keep the implementation replaceable until acoustic tests show what works.

### Milestone 5 — Service and patterns

- Add UI/alarm priorities.
- Implement a small set of UI sounds and at least two alarm patterns.
- Integrate with button handling and the alarm service.
- Verify that playback does not interfere with display refresh, input handling or clock updates.

## 13. Acceptance criteria

The first usable version is complete when:

- Playback is fully non-blocking.
- The buzzer is silenced after completion and cancellation.
- UI feedback is short and noticeably less intrusive than the original continuous beep.
- Alarm patterns are clearly distinguishable from UI feedback.
- An alarm can interrupt UI feedback.
- Sound playback does not interfere with display scanning, RTC access or input processing.
- Frequencies and timings are data, not scattered constants in application code.

## 14. Explicitly deferred

Do not implement these until the basic engine has been tested:

- True polyphony or multi-voice mixing.
- Arbitrary sampled waveforms.
- Audio DAC or external amplifier support.
- A complex music notation or MIDI-like sequencer.
- A general-purpose synthesizer API.

If richer sound is eventually required, reassess the transducer and output hardware instead of continually increasing the complexity of the onboard piezo driver.
