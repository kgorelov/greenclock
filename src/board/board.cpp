#include "board/board.hpp"

#include <cstdio>

#include "board_pico_clock_green.hpp"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pico/stdio_usb.h"
#include "pico/stdlib.h"
#include "pico/version.h"

#ifndef FIRMWARE_NAME
#define FIRMWARE_NAME "pico_clock_green"
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "0.1.0"
#endif

namespace board {

namespace {

void init_output_pin(uint32_t pin, bool initial_level) {
    gpio_init(pin);
    gpio_put(pin, initial_level ? 1 : 0);
    gpio_set_dir(pin, GPIO_OUT);
}

void init_input_pin_pullup(uint32_t pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

}  // namespace

void Board::init() {
    stdio_init_all();

    // Blank the LED matrix immediately so shift register power-on state is not displayed.
    init_output_pin(kPinMatrixOe, kMatrixOeActiveLow);
    init_output_pin(kPinMatrixLatch, false);
    init_output_pin(kPinMatrixClk, false);
    init_output_pin(kPinMatrixSdi, false);
    init_output_pin(kPinMatrixRowA0, false);
    init_output_pin(kPinMatrixRowA1, false);
    init_output_pin(kPinMatrixRowA2, false);

    // Silence the active buzzer at boot.
    init_output_pin(kPinBuzzer, false);

    // Configure buttons as active-low inputs with internal pull-ups.
    init_input_pin_pullup(kPinButtonBack);
    init_input_pin_pullup(kPinButtonNext);
    init_input_pin_pullup(kPinButtonSelect);

#ifdef PICO_DEFAULT_LED_PIN
    init_output_pin(PICO_DEFAULT_LED_PIN, false);
#endif
}

void Board::set_status_led(bool on) {
#ifdef PICO_DEFAULT_LED_PIN
    gpio_put(PICO_DEFAULT_LED_PIN, on ? 1 : 0);
#else
    (void)on;
#endif
}

bool Board::is_usb_serial_connected() const {
    return stdio_usb_connected();
}

void Board::print_boot_banner() const {
    const uint32_t sys_clk_hz = clock_get_hz(clk_sys);

    std::printf("\n========================================\n");
    std::printf("%s v%s\n", FIRMWARE_NAME, FIRMWARE_VERSION);
    std::printf("Build: %s %s\n", __DATE__, __TIME__);
    std::printf("Pico SDK: %s | Board: %s\n", PICO_SDK_VERSION_STRING, PICO_BOARD);
    std::printf("clk_sys: %lu Hz\n", static_cast<unsigned long>(sys_clk_hz));
    std::printf("Pin mapping (Waveshare Pico-Clock-Green):\n");
    std::printf("  Buttons (active-low): BACK=GP%lu NEXT=GP%lu SELECT=GP%lu\n",
                static_cast<unsigned long>(kPinButtonBack),
                static_cast<unsigned long>(kPinButtonNext),
                static_cast<unsigned long>(kPinButtonSelect));
    std::printf("  Matrix: CLK=GP%lu SDI=GP%lu LE=GP%lu OE=GP%lu A0..2=GP%lu,GP%lu,GP%lu\n",
                static_cast<unsigned long>(kPinMatrixClk),
                static_cast<unsigned long>(kPinMatrixSdi),
                static_cast<unsigned long>(kPinMatrixLatch),
                static_cast<unsigned long>(kPinMatrixOe),
                static_cast<unsigned long>(kPinMatrixRowA0),
                static_cast<unsigned long>(kPinMatrixRowA1),
                static_cast<unsigned long>(kPinMatrixRowA2));
    std::printf("  RTC (I2C%lu @ 0x%02X): SDA=GP%lu SCL=GP%lu SQW=GP%lu\n",
                static_cast<unsigned long>(kRtcI2cIndex),
                kRtcI2cAddress,
                static_cast<unsigned long>(kPinRtcSda),
                static_cast<unsigned long>(kPinRtcScl),
                static_cast<unsigned long>(kPinRtcSqw));
    std::printf("  Buzzer=GP%lu | ADC: LDR=GP%lu(ch%lu) VSYS=GP%lu(ch%lu)\n",
                static_cast<unsigned long>(kPinBuzzer),
                static_cast<unsigned long>(kPinLdrAdc),
                static_cast<unsigned long>(kLdrAdcChannel),
                static_cast<unsigned long>(kPinVsysAdc),
                static_cast<unsigned long>(kVsysAdcChannel));
    std::printf("  Initial button levels (raw): BACK=%d NEXT=%d SELECT=%d\n",
                gpio_get(kPinButtonBack) ? 1 : 0,
                gpio_get(kPinButtonNext) ? 1 : 0,
                gpio_get(kPinButtonSelect) ? 1 : 0);
    std::printf("========================================\n");
}

}  // namespace board
