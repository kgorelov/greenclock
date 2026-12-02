#pragma once

#include <cstdint>

namespace board {

// -----------------------------------------------------------------------------
// Waveshare Pico-Clock-Green (RP2040 / Raspberry Pi Pico) pin mapping
// Validated against Waveshare reference firmware (define.h / Pico-Clock-Green.c)
// -----------------------------------------------------------------------------

// Buttons (digital inputs, internal pull-up enabled, active-low: 0 = pressed)
// Ordered top-to-bottom on the Waveshare Pico-Clock-Green right edge:
inline constexpr uint32_t kPinButtonBack = 2;     // GP2  - K0 / Back / Cancel
inline constexpr uint32_t kPinButtonNext = 17;    // GP17 - K1 / Next
inline constexpr uint32_t kPinButtonSelect = 15;  // GP15 - K2 / Select / Save (GPIO_FUNC_SIO; shares Slice 7 / PWM7_B)
inline constexpr bool kButtonActiveLow = true;

// 8x24 LED Matrix shift registers & 3-to-8 row multiplexer
inline constexpr uint32_t kPinMatrixClk = 10;    // GP10 - SPI1 SCK / shift clock
inline constexpr uint32_t kPinMatrixSdi = 11;    // GP11 - SPI1 TX / serial data
inline constexpr uint32_t kPinMatrixLatch = 12;  // GP12 - LE (pulse high->low to latch)
inline constexpr uint32_t kPinMatrixOe = 13;     // GP13 - OE / PWM6_B (active-low: 0=ON, 1=blank)
inline constexpr uint32_t kPinMatrixRowA0 = 16;  // GP16 - Row decoder A0
inline constexpr uint32_t kPinMatrixRowA1 = 18;  // GP18 - Row decoder A1
inline constexpr uint32_t kPinMatrixRowA2 = 22;  // GP22 - Row decoder A2

inline constexpr bool kMatrixOeActiveLow = true;
inline constexpr int kDisplayWidth = 24;
inline constexpr int kDisplayHeight = 8;
inline constexpr int kTextViewportX = 2;
inline constexpr int kTextViewportY = 1;
inline constexpr int kTextViewportWidth = 22;
inline constexpr int kTextViewportHeight = 7;

// DS3231 RTC (I2C1, 100 kHz)
inline constexpr uint32_t kRtcI2cIndex = 1;
inline constexpr uint32_t kPinRtcSda = 6;       // GP6 - I2C1 SDA
inline constexpr uint32_t kPinRtcScl = 7;       // GP7 - I2C1 SCL
inline constexpr uint32_t kPinRtcSqw = 3;       // GP3 - SQW / INT (optional, 0R on PCB)
inline constexpr uint8_t kRtcI2cAddress = 0x68;
inline constexpr uint32_t kRtcI2cBaudrateHz = 100'000;

// Onboard piezo buzzer (~2.4 kHz nominal; passive vs. active characterised in Milestone 3).
// Driven via PWM Slice 7 Channel A (GP14 = PWM7_A) and forced LOW via GPIO_FUNC_SIO when silent.
// GP15 (kPinButtonSelect) shares Slice 7 (PWM7_B) strictly as a GPIO_FUNC_SIO input, giving
// PwmPiezoDriver exclusive ownership of PWM Slice 7 (DisplayMatrix OE uses Slice 6 on GP13).
inline constexpr uint32_t kPinBuzzer = 14;      // GP14 - PWM7_A / GPIO

// Analogue inputs (ADC)
inline constexpr uint32_t kPinLdrAdc = 26;      // GP26 - ADC0 (higher raw = darker)
inline constexpr uint32_t kLdrAdcChannel = 0;
inline constexpr uint32_t kPinVsysAdc = 29;     // GP29 - ADC3 (VSYS / 3)
inline constexpr uint32_t kVsysAdcChannel = 3;

}  // namespace board
