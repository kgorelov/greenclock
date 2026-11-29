# Pico Clock Green Firmware --- Architecture and Prototype Design

**Status:** Initial implementation specification\
**Target hardware:** Waveshare Pico-Clock-Green with Raspberry Pi Pico /
RP2040\
**Implementation language:** C++17 (with C-compatible hardware
boundaries where useful)\
**Platform:** Raspberry Pi Pico SDK\
**Execution model:** Single-core cooperative event loop; no RTOS\
**Document scope:** First useful prototype, designed to grow into a
small multi-application firmware platform

------------------------------------------------------------------------

## 1. Goals and non-goals

### 1.1 Goals

Build firmware that:

1.  Boots reliably and initialises the clock hardware.
2.  Displays the current time using the onboard LED matrix.
3.  Reads the three physical buttons with debouncing and
    short/long-press events.
4.  Reads and sets time through the onboard DS3231 RTC.
5.  Provides a basic alarm service and drives the buzzer.
6.  Supports manual display brightness and optionally automatic
    brightness from the LDR.
7.  Separates hardware drivers, system services, UI infrastructure and
    foreground applications.
8.  Can later host additional foreground applications (thermometer,
    weather, timer, settings) without redesigning the foundation.

### 1.2 Non-goals for the first prototype

Do not initially implement:

-   FreeRTOS, Zephyr or another RTOS.
-   Dual-core execution.
-   Dynamic loading of applications.
-   A general-purpose window manager or complex widget toolkit.
-   Networking or weather retrieval.
-   Filesystem-based configuration.
-   A sophisticated power-management framework.
-   A fully general device-driver framework.

The first version should be small, deterministic and easy to debug.

------------------------------------------------------------------------

## 2. Hardware overview

Pico-Clock-Green contains:

-   RP2040-based Raspberry Pi Pico.
-   Monochrome 8 × 24 LED matrix (divided into dedicated status indicator
    areas and a 7 × 22 character canvas).
-   LED matrix driver circuitry based on two 16-bit serial shift
    registers (SM5166P / SM16106SC or equivalent, 24 active column outputs
    plus 8 unused/padding outputs) and a 3-to-8 row multiplexer.
-   DS3231 RTC with coin-cell backup and integrated temperature sensor.
-   Three active-low buttons with internal pull-ups: SET/FUNCTION, UP and
    DOWN.
-   Active DC piezo buzzer (driven by simple GPIO high/low level).
-   LDR ambient-light sensor (on ADC0 / GP26) and power-supply voltage
    sense (on ADC3 / GP29).

The LED matrix is not a conventional framebuffer display. It is
multiplexed: 24 column bits are shifted into the driver (inside a 32-bit
transfer), and one of eight rows is selected via the 3-to-8 decoder (`A0`,
`A1`, `A2`).

### 2.1 Board pin mapping

The following mapping is validated against the Waveshare Pico-Clock-Green
reference firmware (`define.h` and `Pico-Clock-Green.c`):

  ------------------------------------------------------------------------
  Function                               RP2040 GPIO Notes
  --------------------- ---------------------------- ---------------------
  Button SET / FUNCTION (K0)                     GP2 Digital input,
                                                     internal pull-up,
                                                     active-low (`0` =
                                                     pressed). (Note:
                                                     swapped vs. Bridle
                                                     docs!)

  RTC SQW / interrupt                            GP3 Digital input
                                                     (`SQW`). Optional;
                                                     requires 0R resistor
                                                     on board if used.

  RTC SDA                                        GP6 I2C1 SDA (100 kHz,
                                                     internal pull-up
                                                     enabled)

  RTC SCL                                        GP7 I2C1 SCL (100 kHz,
                                                     internal pull-up
                                                     enabled)

  Matrix shift clock (`CLK`)                    GP10 SPI1 SCK (or GPIO /
                                                     PIO output)

  Matrix serial data (`SDI`)                    GP11 SPI1 TX (or GPIO /
                                                     PIO output)

  Matrix latch (`LE`)                           GP12 GPIO output; pulse
                                                     high then low
                                                     (`LE_HIGH; LE_LOW;`)
                                                     to latch shifted row

  Matrix output enable (`OE`)                   GP13 GPIO / PWM6_B output;
                                                     **active-low** (`0` =
                                                     LEDs ON / enabled,
                                                     `1` = LEDs OFF /
                                                     blanked)

  Buzzer (`BUZZ`)                               GP14 GPIO output (or
                                                     PWM7_A); active-high
                                                     (`1` = sound ON, `0`
                                                     = OFF). Reference
                                                     uses DC level, indicating
                                                     an active buzzer.

  Button DOWN (K2)                              GP15 Digital input,
                                                     internal pull-up,
                                                     active-low (`0` =
                                                     pressed). (Note:
                                                     swapped vs. Bridle
                                                     docs!)

  Matrix row address `A0`                       GP16 GPIO output (row bit
                                                     0)

  Button UP (K1)                                GP17 Digital input,
                                                     internal pull-up,
                                                     active-low (`0` =
                                                     pressed)

  Matrix row address `A1`                       GP18 GPIO output (row bit
                                                     1)

  Matrix row address `A2`                       GP22 GPIO output (row bit
                                                     2)

  LDR analogue input (`ADC_Light`)              GP26 ADC0 (`adc_select_input(0)`).
                                                     Note: higher ADC value
                                                     (> 2800) corresponds
                                                     to darker ambient
                                                     light.

  Supply voltage sense (`ADC_VCC`)              GP29 ADC3 (`adc_select_input(3)`).
                                                     Measures `VSYS / 3`
                                                     (`voltage = 3 * raw * 3.3f / 4096`).
  ------------------------------------------------------------------------

**Important:** keep all pin assignments in one board-specific
header/configuration file (`board_pico_clock_green.hpp`). Note that the
reference firmware configures `GP2` as `SET_FUNCTION` and `GP15` as `DOWN`,
which is the reverse of some third-party documentation (such as Bridle).

### 2.2 Matrix layout, shift protocol and special indicator LEDs

Inspection of the Waveshare reference code (`define.h` and
`Pico-Clock-Green.c`) reveals several essential physical layout details:

1.  **Dedicated indicator pixels vs. main character canvas:**
    The 24 × 8 matrix is not a uniform undifferentiated grid on the front
    panel; the physical overlay dedicates the leftmost 2 columns
    (`x = 0..1`) and the top row (`y = 0`) to labeled status indicators and
    weekday markers:
    -   **Columns `x = 0..1` (`disp_offset = 2`):** Dedicated to left-side
        status icons across rows `y = 0..7`:
        -   `y = 0`, `x = 0..1`: Move / Scroll indicator (`dis_move_open`)
        -   `y = 1`, `x = 0..1`: Alarm enabled (`dis_Alarm_en`)
        -   `y = 2`, `x = 0..1`: CountDown indicator (`dis_CountDown`)
        -   `y = 3`, `x = 0`: `°F` flag (`dis_F_flag`), `x = 1`: `°C` flag
            (`dis_C_flag`)
        -   `y = 4`, `x = 0`: `AM` flag (`dis_AM`), `x = 1`: `PM` flag
            (`dis_PM`)
        -   `y = 5`, `x = 0..1`: CountUp indicator (`dis_CountUp`)
        -   `y = 6`, `x = 0..1`: Hourly chime (`dis_hourly_chime`)
        -   `y = 7`, `x = 0..1`: Auto-brightness (`dis_Auto_light`)
    -   **Row `y = 0` (`x = 2..23`):** Dedicated to top-row weekday
        indicators (pairs of horizontal pixels under printed Mon--Sun
        labels) and backlight indicators:
        -   Mon: `x = 3, 4`
        -   Tue: `x = 6, 7`
        -   Wed: `x = 9, 10`
        -   Thu: `x = 12, 13`
        -   Fri: `x = 15, 16`
        -   Sat: `x = 18, 19`
        -   Sun: `x = 21, 22`
        -   Backlight / auxiliary markers: `x = 2, 5` (`back_light_on`)
    -   **Main character canvas (`x = 2..23`, `y = 1..7`):** A **22 × 7**
        dot-matrix region used for rendering digits and text (e.g., four
        4 × 7 digits and a 2 × 7 colon at `x` offsets `0, 5, 10, 13, 18`
        plus `disp_offset = 2`).

2.  **32-bit shift register bit ordering:**
    For each row `y` (`0..7`), the reference firmware shifts 4 bytes (32
    bits): `disp_buf[0 + y]`, `disp_buf[8 + y]`, `disp_buf[16 + y]`, and
    `disp_buf[24 + y]`. Each byte is shifted **LSB-first** (bit 0 first,
    bit 7 last).
    -   The first 3 bytes (24 bits) correspond to columns `x = 0..23`.
    -   The 4th byte (`disp_buf[24 + y]`) is shifted last and pushes the
        first 24 bits into their final positions in the shift register chain
        (or serves as 8 trailing padding bits, depending on which end of the
        two 16-bit shift registers is wired to the 24 columns).
    -   **Crucial Pico SDK SPI caveat:** The RP2040's PL022 hardware SPI
        peripheral (`hardware_spi`) **only supports `SPI_MSB_FIRST`** in
        hardware (`spi_set_format()` asserts `order == SPI_MSB_FIRST`). If
        `SPI1` is used to shift row data, each byte (or 32-bit word) must be
        bit-reversed in software before transmission. Alternatively, fast
        SIO GPIO bit-banging (~1--2 µs for 32 bits at 125 MHz) or a tiny PIO
        state machine can shift LSB-first directly.

### 2.3 Display implementation implications

The display driver should own the matrix scan mechanism. No application
or UI component should manipulate GPIOs or matrix shift registers
directly.

For the first prototype, a hardware timer-driven scan (e.g., `add_repeating_timer_ms(-1, ...)` for 1 kHz row rate / 125 Hz frame rate) is a solid starting point:

1.  Disable output (`OE = 1`, blanking the display to prevent ghosting).
2.  Shift the next row's 32-bit pattern (24 column bits + 8 padding bits,
    accounting for LSB-first bit order).
3.  Pulse the latch (`LE = 1` then `LE = 0`).
4.  Set the row address (`A0 = row & 1`, `A1 = (row >> 1) & 1`,
    `A2 = (row >> 2) & 1`).
5.  Enable output (`OE = 0`) or apply PWM duty cycle on `OE` (GP13 is
    `PWM6_B`) for smooth hardware-assisted brightness control without
    needing a high-frequency secondary timer ISR.
6.  Advance to the next row (`0..7`).

Keep the scan routine short and bounded.

------------------------------------------------------------------------

## 3. Architectural overview

Use four logical layers:

``` text
+-------------------------------------------------------+
|                  Foreground application               |
|             Clock App (first implementation)         |
+-------------------------------------------------------+
|                    UI infrastructure                  |
|       Screen, input actions, text and graphics        |
+-------------------------------------------------------+
|                    System services                    |
|   Clock / Alarm / Brightness / Configuration / Sound  |
+-------------------------------------------------------+
|                 Hardware abstraction                  |
|   Display / Buttons / RTC / LDR / Buzzer / Board      |
+-------------------------------------------------------+
|                 Raspberry Pi Pico SDK                 |
|          GPIO / SPI / I2C / ADC / PWM / Timer          |
+-------------------------------------------------------+
```

Responsibilities:

-   **Hardware abstraction:** talks to physical peripherals and exposes
    small, hardware-oriented APIs.
-   **System services:** implement reusable device-independent behaviour
    such as current time, alarms and brightness policy.
-   **UI infrastructure:** translates application drawing commands into
    the 8 × 24 display and translates button events into UI actions.
-   **Foreground application:** owns the current user-facing screen and
    its interaction state.

The foreground application is singular. Services continue to run
regardless of which application is visible.

### 3.1 Dependency rules

Dependencies should point downwards:

-   Applications may use UI infrastructure and public system-service
    interfaces.
-   UI infrastructure may use abstract display and input interfaces.
-   System services may use hardware interfaces, but should not depend
    on a particular application.
-   Hardware drivers must not know about applications or screens.
-   Drivers should not include application headers.
-   Avoid global access to concrete driver objects. Prefer explicit
    references passed during construction or initialisation.

------------------------------------------------------------------------

## 4. Execution model

### 4.1 One core, cooperative event loop

Run the whole firmware on Core 0 initially. Use the Pico SDK's hardware
facilities for timing and peripheral I/O, but keep application and
service logic in a single cooperative loop.

This avoids locks and data races in the first version. It also makes
event ordering and debugging straightforward.

Suggested main loop:

``` cpp
int main()
{
    Board board;
    board.init();

    Hardware hardware;
    hardware.init(board);

    SystemServices services;
    services.init(hardware);

    UiRuntime ui;
    ui.init(hardware.display(), hardware.buttons());

    ApplicationManager apps;
    apps.start_initial_app(services, ui);

    while (true)
    {
        const uint64_t now_us = time_us_64();

        hardware.poll(now_us);       // Non-blocking input/sensor housekeeping
        services.process(now_us);    // Clock, alarms, brightness, sound
        ui.process(now_us);           // UI event routing and redraw scheduling
        apps.process(now_us);         // Foreground app state machine

        hardware.display().present_if_dirty();

        // Sleep briefly or wait for an event; do not busy-wait at full speed.
        tight_loop_contents();
    }
}
```

The exact ordering can be refined, but it should remain consistent. Each
`process()` call must return quickly and must not wait for a peripheral
or a long operation.

### 4.2 Timing

Use `time_us_64()` or another monotonic SDK time source for elapsed-time
measurement and scheduling. Do not use the RTC wall clock for debounce
intervals, animation timing or timeouts.

Use monotonic time for:

-   Button debounce and press duration.
-   Alarm-service polling cadence.
-   Display redraw deadlines.
-   Buzzer note duration.
-   Sensor sampling cadence.
-   UI timeout and scrolling.

Use the DS3231 for calendar/wall-clock time.

Avoid `sleep_ms()` inside drivers and services. A short sleep/yield at
the end of the main loop is acceptable only if it does not interfere
with display refresh. If display scanning is timer-driven, the
foreground loop can sleep more freely.

### 4.3 Interrupt policy

Interrupt handlers should be short and should not perform application
logic.

Suitable ISR work:

-   Acknowledge/record a hardware event.
-   Capture a timestamp or increment a counter.
-   Signal that a scan step or input sample is due.

Do not call complex C++ code, perform I2C transactions, format strings,
render UI or execute alarm policy inside an ISR.

For the first prototype, button GPIO interrupts are not required;
periodic polling is simpler and adequate. The display scan may use a
hardware timer interrupt if required by the driver design.

------------------------------------------------------------------------

## 5. Hardware abstraction and drivers

Create one driver per physical function. Keep board-specific pin
assignments in `board_pico_clock_green.hpp` or equivalent.

Suggested interfaces:

``` cpp
struct DateTime {
    int year;
    int month;
    int day;
    int weekday; // Define convention explicitly, e.g. 0=Sunday
    int hour;
    int minute;
    int second;
};

class IRtc {
public:
    virtual bool begin() = 0;
    virtual bool read(DateTime& out) = 0;
    virtual bool set(const DateTime& value) = 0;
    virtual bool read_temperature_c(float& out) = 0;
    virtual ~IRtc() = default;
};

class IButtons {
public:
    virtual void poll(uint64_t now_us) = 0;
    virtual bool pop_event(/* ButtonEvent& out */) = 0;
    virtual ~IButtons() = default;
};

class IBuzzer {
public:
    virtual void start() = 0; // Active DC buzzer (optional frequency_hz parameter if PWM is used)
    virtual void stop() = 0;
    virtual ~IBuzzer() = default;
};

class ILightSensor {
public:
    virtual bool read_raw(uint16_t& value) = 0;
    virtual ~ILightSensor() = default;
};
```

For the display, use a small pixel/framebuffer-oriented interface:

``` cpp
class IDisplay {
public:
    virtual void begin() = 0;
    virtual void clear() = 0;
    virtual void set_pixel(int x, int y, bool on) = 0;
    virtual void set_brightness(uint8_t level) = 0; // Document range
    virtual void present_if_dirty() = 0;
    virtual ~IDisplay() = default;
};
```

Pure virtual interfaces are optional. On a small MCU, concrete classes
and compile-time composition are also reasonable. The important
requirement is dependency separation, not a particular C++ abstraction
technique.

### 5.1 Display driver

Responsibilities:

-   Own the 8 × 24 logical framebuffer.
-   Map logical pixels to physical row/column bits (`x = 0..23` maps to
    bit `x % 8` of byte `x / 8` in each row).
-   Apply the physical 32-bit shift format (3 column bytes + 1 padding
    byte shifted LSB-first). Note that if RP2040 `hardware_spi` (`spi1`) is
    used, each byte must be bit-reversed in software because the PL022 SPI
    peripheral only supports `SPI_MSB_FIRST`; alternatively, use fast GPIO
    bit-banging or PIO for native LSB-first shifting.
-   Scan all eight rows continuously via a repeating hardware timer (e.g.,
    1 ms per row / 125 Hz refresh rate).
-   Control brightness cleanly via hardware PWM on the active-low `OE` pin
    (GP13 = `PWM6_B`) during the row dwell period (disabling output while
    shifting/latching/switching row address to prevent ghosting), avoiding
    the reference firmware's buggy `150 us` nested repeating timer.
-   Expose a simple pixel or framebuffer API to the renderer.

Suggested internal representation:

``` cpp
static constexpr int kDisplayWidth = 24;
static constexpr int kDisplayHeight = 8;

using Framebuffer = std::array<uint32_t, kDisplayHeight>;
```

Use only the 24 relevant bits in each row in the logical framebuffer
(bit `x` corresponds to column `x`). Convert to the 32-bit hardware shift
word in the low-level driver.

Separate: - `DisplayDriver`: hardware scan and 24 × 8 framebuffer. -
`DisplayRenderer` / `Canvas`: fonts, glyphs, text, numbers, layout within
the 22 × 7 text viewport (`x = 2..23, y = 1..7`), and semantic helpers for
the top-row weekday indicators (`y = 0`) and left-column status flags
(`x = 0..1`).

The driver should never know what a clock digit or alarm icon means.

### 5.2 RTC driver

Implement a DS3231 driver over I2C1 (`i2c1` at 100 kHz, I2C address `0x68`,
GP6 = SDA, GP7 = SCL with pull-ups enabled).

Responsibilities:

-   Read and write calendar registers (`0x00..0x06`) using bounded timeouts
    (e.g., `i2c_write_timeout_us` / `i2c_read_timeout_us` rather than
    indefinite `i2c_write_blocking` / `i2c_read_blocking` so a bus fault
    cannot hang the main loop).
-   Convert and validate BCD values.
-   Handle 12/24-hour register format (`bit 6` of register `0x02`) and
    weekday convention (`1..7`, where the reference firmware maps `1 = Monday`
    through `7 = Sunday`) consistently.
-   Read temperature from registers `0x11` (signed integer °C) and `0x12`
    (upper 2 bits = fractional `0.25 °C` steps). Do not force the `CONV` bit
    (`0x20` in `0x0E`) on every temperature read as the reference code does.
-   Report I2C and invalid-register errors (including checking the OSF
    Oscillator Stop Flag in status register `0x0F`).
-   Optionally expose alarm registers (`0x07..0x0D`) later.

The first prototype can implement software alarm evaluation by reading
the RTC time periodically. The DS3231's hardware alarm and interrupt
output (`SQW` on GP3) can be added later if needed.

Do not silently treat an I2C failure as a valid time. Preserve the last
known good time and expose an RTC fault status to the system/UI.

### 5.3 Button driver

Represent buttons as logical controls (`SET_FUNCTION` = GP2, `UP` = GP17,
`DOWN` = GP15; all configured as inputs with internal pull-ups enabled,
active-low `gpio_get(pin) == 0` when pressed):

``` cpp
enum class Button {
    Set,
    Up,
    Down
};

enum class ButtonEventType {
    Press,
    Release,
    Click,
    LongPress,
    Repeat
};

struct ButtonEvent {
    Button button;
    ButtonEventType type;
    uint64_t timestamp_us;
};
```

Implement:

-   Stable-state debounce (e.g., 20--50 ms).
-   Press and release detection.
-   Click generation on release if no long press occurred.
-   Long-press generation immediately upon holding past a configurable
    threshold (e.g., 500--800 ms, rather than waiting for button release as
    the reference firmware does).
-   Optional key repeat for adjustment screens.

Do not hard-code application actions into the driver. The driver reports
physical interaction events; the active application decides what they
mean.

Choose and document a debounce interval and long-press threshold. Make
them configuration constants, not scattered literals.

### 5.4 Buzzer driver

The Waveshare reference firmware drives `BUZZ` (GP14) as a simple DC GPIO
output (`gpio_put(BUZZ, 1)` to sound, `gpio_put(BUZZ, 0)` to stop), which
indicates an onboard **active piezo buzzer** with an internal oscillator.

Expose non-blocking sound control. Do not implement alarm sound with
blocking delays.

A simple first API can be:

``` cpp
void start(); // Or start_tone(uint16_t frequency_hz) if PWM modulation on GP14 (PWM7_A) is used
void stop();
```

A `SoundService` can play beep/alarm patterns by scheduling on/off
transitions against monotonic time.

### 5.5 Light and supply voltage sensors

Read the LDR on GP26 (`ADC0`, `adc_select_input(0)`) through the RP2040 ADC.
Note that on this board, higher raw 12-bit ADC readings correspond to darker
ambient conditions (the reference firmware dims the display when
`adc_light > 2800`). Return raw readings from the driver; keep calibration,
thresholds and hysteresis in the brightness service.

Optionally, also expose the supply voltage channel on GP29 (`ADC3`,
`adc_select_input(3)`), which measures `VSYS / 3`
(`voltage = raw * 3.0f * 3.3f / 4096.0f`).

------------------------------------------------------------------------

## 6. System services

Services are long-lived system components. They continue processing
while the foreground application changes.

### 6.1 Clock service

Responsibilities:

-   Maintain the last successfully read wall-clock time.
-   Synchronise from the DS3231 at a sensible interval.
-   Provide current time to applications.
-   Provide a clear API for setting time.
-   Track RTC validity and last read error.

A useful API:

``` cpp
class ClockService {
public:
    void process(uint64_t now_us);
    bool get_time(DateTime& out) const;
    bool set_time(const DateTime& value);
    bool is_valid() const;
};
```

Do not read the RTC over I2C every time the display is rendered. The
service should refresh its cached time on a schedule and derive elapsed
seconds from a monotonic timestamp between RTC reads.

For the first version, a one-second RTC refresh is simple and robust.
Optimise later if needed.

### 6.2 Alarm service

Responsibilities:

-   Store alarm definitions.
-   Determine whether an alarm matches the current date/time.
-   Trigger sound through the sound/buzzer abstraction.
-   Track whether an alarm is currently ringing.
-   Support dismiss and snooze actions in a later iteration.

Initial alarm model:

``` cpp
struct Alarm {
    bool enabled;
    uint8_t hour;
    uint8_t minute;
    uint8_t weekday_mask; // Define bit 0..6 convention
};
```

Prevent repeated triggering during the same matching minute. Track the
last fired date and minute, or use an equivalent unique occurrence key.

The alarm service must not depend on the Clock App being visible.

### 6.3 Brightness service

Responsibilities:

-   Support manual brightness.
-   Optionally sample the LDR periodically.
-   Convert sensor readings into a brightness level.
-   Apply hysteresis/smoothing to avoid visible flicker.
-   Send the resulting level to the display driver.

Keep manual and automatic modes distinct. The service, not the display
driver, decides the desired brightness.

### 6.4 Sound service

Optional for the very first display prototype, but useful once alarms
are introduced.

Responsibilities:

-   Play non-blocking patterns.
-   Manage priority between alarm sound and button feedback.
-   Stop or replace a currently playing pattern.
-   Use monotonic deadlines.

The buzzer driver remains a low-level tone output device.

### 6.5 Configuration service

For the first prototype, configuration may be held in RAM with
compile-time defaults. Add persistent storage only when the basic
interaction model works.

When persistence is added, store a versioned structure with: - Magic
identifier. - Schema version. - Payload length. - Configuration
fields. - Checksum or CRC.

Use the Pico SDK flash APIs carefully: flash erase/program operations
have execution constraints and should not be performed casually from
arbitrary contexts. Persist only on explicit changes, not on every loop
iteration.

------------------------------------------------------------------------

## 7. UI infrastructure

The display is small and specialised. Avoid building a general
desktop-style GUI toolkit.

Use a lightweight renderer with:

-   A 24 × 8 full logical coordinate system, plus awareness of the board's
    physical layout:
    -   Left status indicator columns (`x = 0..1`, `y = 0..7`): semantic
        flags for Move/Scroll, Alarm, CountDown, °F/°C, AM/PM, CountUp,
        Hourly Chime and Auto-light.
    -   Top weekday indicator row (`x = 2..23`, `y = 0`): pairs of LEDs for
        Monday through Sunday (plus auxiliary markers at `x = 2, 5`).
    -   Main character viewport (`x = 2..23`, `y = 1..7`): a 22 × 7 area
        where 4 × 7 (or 5 × 7) characters and digits are drawn with an
        implicit or explicit `x_offset = 2`, `y_offset = 1`.
-   A small bitmap font (4 × 7 digits/letters and 2 × 7 punctuation such as
    `:` and `-`, matching the 22 × 7 main character area where `HH:MM` fits
    at `x` offsets `0, 5, 10, 13, 18` relative to `x_offset = 2`).
-   Glyph and text drawing.
-   Numeric formatting helpers.
-   Semantic helper methods for setting status indicators and weekday markers
    without scattering raw bit-masking across applications.
-   Optional clipping.
-   A dirty flag or frame comparison to avoid unnecessary updates.

Suggested interface:

``` cpp
enum class StatusIndicator {
    Move,
    Alarm,
    CountDown,
    Fahrenheit,
    Celsius,
    Am,
    Pm,
    CountUp,
    HourlyChime,
    AutoLight
};

class Canvas {
public:
    void clear();
    void clear_text_area(); // Clears x=2..23, y=1..7 while preserving indicators
    void pixel(int x, int y, bool on);
    void text(int x, int y, const char* value); // Relative to 22x7 text area or absolute
    void glyph(int x, int y, char c);
    void number(int x, int y, int value, unsigned width);
    void set_indicator(StatusIndicator indicator, bool on);
    void set_weekday(int weekday_1_to_7, bool on);
};
```

The renderer draws into a logical framebuffer. The display driver owns
physical refresh.

### 7.1 Screen lifecycle

The active application should have a simple lifecycle:

``` cpp
class IApplication {
public:
    virtual void on_enter() = 0;
    virtual void on_exit() = 0;
    virtual void handle_event(const ButtonEvent& event) = 0;
    virtual void process(uint64_t now_us) = 0;
    virtual void render(Canvas& canvas) = 0;
    virtual ~IApplication() = default;
};
```

The application manager owns exactly one active application. It routes
button events to that application, calls its `process()` method and asks
it to render when needed.

Avoid dynamic allocation. Statically allocate application instances and
switch between them by reference/pointer.

### 7.2 Rendering policy

Applications should not render continuously at maximum loop speed.

Use one of these simple approaches:

-   Application marks its screen dirty when state changes.
-   Application requests a redraw deadline (for example, once per second
    for a clock).
-   UI runtime renders only when dirty or when a scheduled animation
    update is due.

The display scan itself is independent of UI redraw frequency.

------------------------------------------------------------------------

## 8. First application: Clock App

The first application should prove the complete path from RTC to visible
output and button interaction.

### 8.1 Responsibilities

-   Display hours and minutes.
-   Display a colon or separator if the font/layout supports it.
-   Optionally show weekday or date in a secondary view.
-   Provide access to time-setting and alarm-setting screens.
-   Show an RTC fault indication if time is unavailable.
-   Display alarm-enabled status.

### 8.2 Suggested interaction model

Keep the initial interaction deliberately simple:

-   Normal mode: display current time.
-   Short SET: enter/advance a small menu.
-   UP/DOWN: move through menu items or adjust a selected value.
-   Long SET: confirm/enter the selected item.
-   Long DOWN: back/cancel.

This is only a proposed initial mapping. Finalise the interaction after
testing the physical buttons and deciding how much information can be
comfortably shown on the matrix.

Use explicit UI states rather than nested blocking loops:

``` text
ClockHome
  ├── MainMenu
  ├── SetTime
  ├── AlarmList
  └── SetAlarm
```

Each state handles events and updates its own data. No state should
block waiting for a button.

------------------------------------------------------------------------

## 9. Event flow

Example: a user changes the alarm time.

``` text
Physical button
    |
    v
ButtonDriver
    | emits ButtonEvent
    v
ApplicationManager
    |
    v
ClockApp / SetAlarm state
    | user confirms
    v
AlarmService
    | updates alarm configuration
    v
ConfigurationService (later persistence)
```

Example: an alarm fires while the Clock App is showing the time:

``` text
DS3231 / ClockService
    |
    v
AlarmService.process()
    |
    v
SoundService
    |
    v
BuzzerDriver
```

The alarm path does not go through the foreground application. The
application may observe alarm state and display an indicator, but it
does not own the alarm's lifetime.

------------------------------------------------------------------------

## 10. Suggested source tree

``` text
pico-clock/
├── CMakeLists.txt
├── README.md
├── cmake/
├── config/
│   └── board_pico_clock_green.hpp
├── src/
│   ├── main.cpp
│   ├── board/
│   │   ├── board.cpp
│   │   └── board.hpp
│   ├── drivers/
│   │   ├── display_matrix.cpp
│   │   ├── display_matrix.hpp
│   │   ├── ds3231.cpp
│   │   ├── ds3231.hpp
│   │   ├── buttons.cpp
│   │   ├── buttons.hpp
│   │   ├── buzzer.cpp
│   │   ├── buzzer.hpp
│   │   ├── light_sensor.cpp
│   │   └── light_sensor.hpp
│   ├── services/
│   │   ├── clock_service.cpp
│   │   ├── clock_service.hpp
│   │   ├── alarm_service.cpp
│   │   ├── alarm_service.hpp
│   │   ├── brightness_service.cpp
│   │   ├── brightness_service.hpp
│   │   ├── sound_service.cpp
│   │   └── sound_service.hpp
│   ├── ui/
│   │   ├── canvas.cpp
│   │   ├── canvas.hpp
│   │   ├── font.cpp
│   │   ├── font.hpp
│   │   └── application.hpp
│   └── apps/
│       ├── application_manager.cpp
│       ├── application_manager.hpp
│       └── clock/
│           ├── clock_app.cpp
│           └── clock_app.hpp
└── tests/
    ├── test_datetime.cpp
    ├── test_alarm_matching.cpp
    └── test_button_state_machine.cpp
```

Do not create empty abstractions just to match this tree. Add modules
when they have a concrete responsibility.

------------------------------------------------------------------------

## 11. Implementation plan

Build in small vertical slices. Keep the device bootable after each
milestone.

### Milestone 0 --- Build and board validation

-   Create a Pico SDK CMake project.
-   Confirm UF2 build/flash/debug workflow.
-   Add serial logging over USB.
-   Validate board revision and GPIO mapping against the schematic.
-   Add a board configuration header with all pin assignments.

**Acceptance:** firmware boots and reports its build/version information
over USB serial.

### Milestone 1 --- Display hardware

-   Implement column shift mechanism (either fast GPIO/PIO LSB-first shift
    or `SPI1` with byte bit-reversal).
-   Implement latch (`LE`), active-low `OE` (with PWM on GP13 / `PWM6_B`
    for brightness) and row-address (`A0`, `A1`, `A2`) control.
-   Implement a low-level row scan driven by a repeating hardware timer.
-   Display a static test pattern verifying the 22 × 7 character canvas,
    top weekday bar (`y = 0`) and left status indicators (`x = 0..1`).
-   Verify orientation, LSB-first bit order, row order and PWM brightness
    control.
-   Add a logical 24 × 8 framebuffer.

**Acceptance:** stable, correctly oriented patterns and text can be
displayed without visible flicker or ghosting.

### Milestone 2 --- Input

-   Read all three buttons.
-   Add debounce and press/release/click events.
-   Add long-press recognition.
-   Print events to USB serial.
-   Verify no repeated or phantom events.

**Acceptance:** button events are reliable and independent of
application code.

### Milestone 3 --- RTC

-   Initialise I2C1.
-   Read DS3231 registers.
-   Implement BCD and date/time conversion.
-   Read temperature.
-   Add time-setting support.
-   Report errors without crashing.

**Acceptance:** current time is displayed and remains correct across MCU
resets, using the RTC backup battery.

### Milestone 4 --- Cooperative runtime and Clock App

-   Add the main event loop.
-   Add ClockService.
-   Add Canvas and a compact font.
-   Add the application interface and manager.
-   Implement the Clock App home screen.
-   Add a basic time-setting screen.

**Acceptance:** the device operates as a usable clock and time can be
adjusted using buttons.

### Milestone 5 --- Alarm and buzzer

-   Implement non-blocking buzzer tones.
-   Implement SoundService.
-   Implement alarm data model and matching.
-   Prevent duplicate firing within a minute.
-   Add alarm enable/disable and basic editing UI.

**Acceptance:** an enabled alarm fires at the configured time even if no
alarm-related screen is active.

### Milestone 6 --- Brightness and persistence

-   Read LDR through ADC.
-   Add manual brightness.
-   Add optional automatic brightness with smoothing/hysteresis.
-   Add versioned configuration persistence.

**Acceptance:** brightness control works and alarm/configuration
settings survive a reboot.

------------------------------------------------------------------------

## 12. Testing strategy

Test logic independently from hardware wherever practical.

Host-side unit tests can cover:

-   Date/time validation and conversion.
-   Weekday calculations.
-   Alarm weekday matching.
-   Duplicate alarm suppression.
-   Button debounce and long-press state machines.
-   Brightness mapping and hysteresis.

On-device tests should cover:

-   Matrix scan stability and all pixels.
-   Button electrical polarity and bounce behaviour.
-   RTC read/write and backup retention.
-   Buzzer tone and stop behaviour.
-   LDR ADC range under different lighting.
-   Recovery from I2C errors.

Keep a serial diagnostic mode or compile-time diagnostics option during
development. It is particularly useful for validating button events, RTC
status, ADC values and display timing.

------------------------------------------------------------------------

## 13. Dual-core strategy

Do not use Core 1 in the first prototype.

The initial cooperative architecture is intentionally designed so that
services have explicit inputs and outputs. If a future feature genuinely
requires concurrent work, Core 1 can be introduced behind a narrow
boundary.

Potential future Core 1 candidates:

-   A sustained display engine, if the chosen scan implementation
    benefits from dedicated execution.
-   Network/weather data acquisition, if the hardware and networking
    stack are later added.
-   Other work with a measurable latency or throughput requirement.

If Core 1 is introduced:

1.  Define ownership of each peripheral and shared data structure.
2.  Use a bounded queue or single-producer/single-consumer ring buffer
    for messages.
3.  Avoid sharing mutable C++ objects without a clear synchronisation
    design.
4.  Keep ISRs short on both cores.
5.  Measure the actual benefit before retaining the added complexity.

The display driver may instead be better served by SPI + DMA, PIO or a
hardware timer on Core 0. A second core is not automatically the best
solution to a timing problem.

------------------------------------------------------------------------

## 14. Design rules

1.  No blocking waits in application or service code.
2.  No I2C transactions, rendering or application logic inside interrupt
    handlers.
3.  Use monotonic time for durations and scheduling; use the RTC for
    calendar time.
4.  Drivers expose hardware capabilities, not product features.
5.  Services own reusable behaviour; applications own foreground
    interaction.
6.  The alarm must work independently of the visible application.
7.  Only the display driver owns physical matrix scanning.
8.  Only the display renderer/UI layer owns fonts and text layout.
9.  Keep board pin mappings in one place.
10. Prefer static allocation and bounded data structures.
11. Handle hardware errors explicitly; do not silently fabricate valid
    readings.
12. Add concurrency only when a measured requirement justifies it.

------------------------------------------------------------------------

## 15. Reference material

-   [Waveshare Pico-Clock-Green
    product/wiki](https://www.waveshare.com/wiki/Pico-Clock-Green)
-   [Waveshare Pico-Clock-Green product
    page](https://www.waveshare.com/product/pico-clock-green.htm)
-   [Bridle: Waveshare Pico Clock Green hardware description and pin
    mapping](https://bridle.tiac-systems.net/doc/latest/bridle/boards/shields/rpi_pico_clock/doc/waveshare_pico_clock_green/index.html)
-   [Raspberry Pi Pico SDK
    documentation](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html)
-   [Analog Devices DS3231
    documentation](https://www.analog.com/en/products/ds3231.html)

The Bridle hardware description is especially useful for understanding
the matrix's shift-register/multiplexer topology and the documented GPIO
assignment. Verify all board-specific electrical details against the
schematic for the exact hardware revision before finalising the driver.
