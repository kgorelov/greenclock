#include "drivers/ds3231.hpp"

#include <array>
#include <cstring>

#include "board_pico_clock_green.hpp"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/error.h"

namespace drivers {

namespace {

constexpr uint8_t kRegSeconds = 0x00;
constexpr uint8_t kRegControl = 0x0E;
constexpr uint8_t kRegStatus = 0x0F;
constexpr uint8_t kRegTempMsb = 0x11;

constexpr uint8_t kCtrlEoscBit = 0x80;   // 0 = oscillator enabled on VBAT
constexpr uint8_t kCtrlIntcnBit = 0x04;  // 1 = interrupt mode on SQW/INT
constexpr uint8_t kStatOsfBit = 0x80;    // Oscillator Stop Flag

constexpr uint kI2cTimeoutUs = 10'000;

i2c_inst_t* rtc_i2c() {
    return (board::kRtcI2cIndex == 0) ? i2c0 : i2c1;
}

}  // namespace

bool Ds3231::begin() {
    i2c_inst_t* i2c = rtc_i2c();
    i2c_init(i2c, board::kRtcI2cBaudrateHz);
    gpio_set_function(board::kPinRtcSda, GPIO_FUNC_I2C);
    gpio_set_function(board::kPinRtcScl, GPIO_FUNC_I2C);
    gpio_pull_up(board::kPinRtcSda);
    gpio_pull_up(board::kPinRtcScl);

    uint8_t ctrl_status[2] = {0, 0};
    if (!read_registers(kRegControl, ctrl_status, sizeof(ctrl_status))) {
        return false;
    }

    // Ensure oscillator stays enabled on VBAT and disable 32kHz output if set.
    uint8_t ctrl = ctrl_status[0];
    ctrl = static_cast<uint8_t>((ctrl & ~kCtrlEoscBit) | kCtrlIntcnBit);
    if (ctrl != ctrl_status[0]) {
        if (!write_registers(kRegControl, &ctrl, 1)) {
            return false;
        }
    }

    oscillator_stopped_ = (ctrl_status[1] & kStatOsfBit) != 0;
    if (oscillator_stopped_) {
        last_error_ = RtcError::OscillatorStopped;
        return false;
    }

    last_error_ = RtcError::None;
    return true;
}

bool Ds3231::read(DateTime& out) {
    std::array<uint8_t, 7> regs{};
    if (!read_registers(kRegSeconds, regs.data(), regs.size())) {
        return false;
    }
    if (!decode_ds3231_registers(regs, out)) {
        last_error_ = RtcError::InvalidData;
        return false;
    }
    last_error_ = RtcError::None;
    return true;
}

bool Ds3231::set(const DateTime& value) {
    std::array<uint8_t, 7> regs{};
    if (!encode_ds3231_registers(value, regs)) {
        last_error_ = RtcError::InvalidData;
        return false;
    }
    if (!write_registers(kRegSeconds, regs.data(), regs.size())) {
        return false;
    }
    if (!clear_oscillator_stopped_flag()) {
        return false;
    }
    oscillator_stopped_ = false;
    last_error_ = RtcError::None;
    return true;
}

bool Ds3231::read_temperature_c(float& out) {
    std::array<uint8_t, 2> regs{};
    if (!read_registers(kRegTempMsb, regs.data(), regs.size())) {
        return false;
    }
    out = decode_ds3231_temperature_c(regs[0], regs[1]);
    last_error_ = RtcError::None;
    return true;
}

bool Ds3231::read_registers(uint8_t start_reg, uint8_t* dst, size_t len) {
    i2c_inst_t* i2c = rtc_i2c();
    const int w = i2c_write_timeout_us(i2c, board::kRtcI2cAddress, &start_reg, 1, true, kI2cTimeoutUs);
    if (w != 1) {
        last_error_ = (w == PICO_ERROR_TIMEOUT) ? RtcError::I2cTimeout : RtcError::I2cError;
        return false;
    }
    const int r = i2c_read_timeout_us(i2c, board::kRtcI2cAddress, dst, len, false, kI2cTimeoutUs);
    if (r != static_cast<int>(len)) {
        last_error_ = (r == PICO_ERROR_TIMEOUT) ? RtcError::I2cTimeout : RtcError::I2cError;
        return false;
    }
    return true;
}

bool Ds3231::write_registers(uint8_t start_reg, const uint8_t* src, size_t len) {
    if (len > 16) {
        last_error_ = RtcError::InvalidData;
        return false;
    }
    uint8_t buf[17];
    buf[0] = start_reg;
    std::memcpy(&buf[1], src, len);

    const int w = i2c_write_timeout_us(rtc_i2c(), board::kRtcI2cAddress, buf, len + 1, false, kI2cTimeoutUs);
    if (w != static_cast<int>(len + 1)) {
        last_error_ = (w == PICO_ERROR_TIMEOUT) ? RtcError::I2cTimeout : RtcError::I2cError;
        return false;
    }
    return true;
}

bool Ds3231::clear_oscillator_stopped_flag() {
    uint8_t status = 0;
    if (!read_registers(kRegStatus, &status, 1)) {
        return false;
    }
    if ((status & kStatOsfBit) != 0) {
        status = static_cast<uint8_t>(status & ~kStatOsfBit);
        return write_registers(kRegStatus, &status, 1);
    }
    return true;
}

}  // namespace drivers
