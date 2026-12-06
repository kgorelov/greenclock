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

void init_output_pin(uint32_t pin, bool initial_level) {
    gpio_put(pin, initial_level ? 1 : 0);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_set_function(pin, GPIO_FUNC_SIO);
}

void init_input_pin_pullup(uint32_t pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

void Board::init() {
    stdio_init_all();

    // Blank the LED matrix OE and silence the buzzer immediately at power-on
    // before peripheral drivers initialize SPI, PWM, and row scanning.
    init_output_pin(kPinMatrixOe, kMatrixOeActiveLow);
    init_output_pin(kPinBuzzer, false);

#ifdef PICO_DEFAULT_LED_PIN
    init_output_pin(PICO_DEFAULT_LED_PIN, false);
#endif

#ifdef PICO_SMPS_MODE_PIN
    // Default SMPS to forced PWM mode to suppress light-load PFM bursts and 3V3 ripple.
    init_output_pin(PICO_SMPS_MODE_PIN, true);
#endif
    smps_pwm_mode_ = true;
}

void Board::set_status_led(bool on) {
#ifdef PICO_DEFAULT_LED_PIN
    gpio_put(PICO_DEFAULT_LED_PIN, on ? 1 : 0);
#else
    (void)on;
#endif
}

void Board::set_smps_pwm_mode(bool pwm) {
    smps_pwm_mode_ = pwm;
#ifdef PICO_SMPS_MODE_PIN
    gpio_put(PICO_SMPS_MODE_PIN, pwm ? 1 : 0);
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
