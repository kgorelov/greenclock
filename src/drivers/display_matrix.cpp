#include "drivers/display_matrix.hpp"

#include "board/board.hpp"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "hardware/sync.h"

namespace drivers {

namespace {

constexpr uint32_t kSpiBaudrateHz = 4'000'000;
constexpr uint16_t kPwmWrap = 255;
constexpr uint32_t kPwmClkDiv = 10;  // 125 MHz / 10 / 256 ~= 48.8 kHz
constexpr int32_t kScanIntervalMs = -1;  // 1 kHz fixed-period row scan (125 Hz frame rate)

constexpr uint8_t kNibbleReverse[16] = {
    0x0, 0x8, 0x4, 0xC, 0x2, 0xA, 0x6, 0xE,
    0x1, 0x9, 0x5, 0xD, 0x3, 0xB, 0x7, 0xF,
};

inline uint8_t reverse_byte(uint8_t value) {
    return static_cast<uint8_t>((kNibbleReverse[value & 0x0Fu] << 4) |
                                kNibbleReverse[(value >> 4) & 0x0Fu]);
}

inline void pulse_latch() {
    gpio_put(board::kPinMatrixLatch, 1);
    __asm volatile("nop\nnop");
    gpio_put(board::kPinMatrixLatch, 0);
}

}  // namespace

void DisplayMatrix::begin() {
    back_buffer_.fill(0);
    front_buffer_.fill(0);
    dirty_ = false;
    current_row_ = 0;
    brightness_ = 0;
    scan_running_ = false;

    // Ensure OE is blanked via SIO and latch/row-decoder pins are initialized
    // before configuring SPI or PWM.
    board::init_output_pin(board::kPinMatrixOe, board::kMatrixOeActiveLow);
    board::init_output_pin(board::kPinMatrixLatch, false);
    board::init_output_pin(board::kPinMatrixRowA0, false);
    board::init_output_pin(board::kPinMatrixRowA1, false);
    board::init_output_pin(board::kPinMatrixRowA2, false);

    // Configure SPI1 for shifting row data (PL022 only supports MSB-first, so bytes are bit-reversed).
    spi_init(spi1, kSpiBaudrateHz);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(board::kPinMatrixClk, GPIO_FUNC_SPI);
    gpio_set_function(board::kPinMatrixSdi, GPIO_FUNC_SPI);

    // Configure PWM on OE (GP13 = PWM6_B), initially disabled until brightness > 0.
    oe_pwm_slice_ = pwm_gpio_to_slice_num(board::kPinMatrixOe);
    oe_pwm_channel_ = pwm_gpio_to_channel(board::kPinMatrixOe);

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_clkdiv_int(&cfg, kPwmClkDiv);
    pwm_config_set_wrap(&cfg, kPwmWrap);
    pwm_config_set_output_polarity(&cfg, false, board::kMatrixOeActiveLow);
    pwm_init(oe_pwm_slice_, &cfg, false);

    stop_scan();
}

void DisplayMatrix::clear() {
    back_buffer_.fill(0);
    dirty_ = true;
}

void DisplayMatrix::set_pixel(int x, int y, bool on) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
        return;
    }
    const uint32_t mask = 1u << static_cast<unsigned>(x);
    if (on) {
        back_buffer_[static_cast<size_t>(y)] |= mask;
    } else {
        back_buffer_[static_cast<size_t>(y)] &= ~mask;
    }
    dirty_ = true;
}

void DisplayMatrix::set_row(int y, uint32_t bits) {
    if (y < 0 || y >= kHeight) {
        return;
    }
    back_buffer_[static_cast<size_t>(y)] = bits & 0x00FFFFFFu;
    dirty_ = true;
}

void DisplayMatrix::set_brightness(uint8_t level) {
    brightness_ = level;
    if (level == 0) {
        stop_scan();
        return;
    }
    // Level 255 uses wrap + 1 (256) so output stays active for 100% of the PWM period.
    const uint16_t compare = (level == 255) ? static_cast<uint16_t>(kPwmWrap + 1) : level;
    pwm_set_chan_level(oe_pwm_slice_, oe_pwm_channel_, compare);
    if (!scan_running_) {
        start_scan();
    }
}

void DisplayMatrix::start_scan() {
    if (scan_running_) {
        return;
    }
    current_row_ = 0;
    pwm_set_enabled(oe_pwm_slice_, true);
    scan_running_ =
        add_repeating_timer_ms(kScanIntervalMs, &DisplayMatrix::scan_timer_callback, this, &scan_timer_);
}

void DisplayMatrix::stop_scan() {
    if (scan_running_) {
        cancel_repeating_timer(&scan_timer_);
        scan_running_ = false;
    }

    // Force OE inactive via SIO and stop PWM/SPI/row switching to avoid audible 1 kHz whine.
    gpio_set_function(board::kPinMatrixOe, GPIO_FUNC_SIO);
    pwm_set_chan_level(oe_pwm_slice_, oe_pwm_channel_, 0);
    pwm_set_enabled(oe_pwm_slice_, false);

    static constexpr uint8_t kZeroRow[4] = {0x00, 0x00, 0x00, 0x00};
    spi_write_blocking(spi1, kZeroRow, sizeof(kZeroRow));
    pulse_latch();

    gpio_put(board::kPinMatrixRowA0, 0);
    gpio_put(board::kPinMatrixRowA1, 0);
    gpio_put(board::kPinMatrixRowA2, 0);
    current_row_ = 0;
}

void DisplayMatrix::present_if_dirty() {
    if (!dirty_) {
        return;
    }
    if (back_buffer_ == front_buffer_) {
        dirty_ = false;
        return;
    }
    const uint32_t irq_state = save_and_disable_interrupts();
    front_buffer_ = back_buffer_;
    dirty_ = false;
    restore_interrupts(irq_state);
}

bool DisplayMatrix::scan_timer_callback(repeating_timer_t* rt) {
    auto* self = static_cast<DisplayMatrix*>(rt->user_data);
    self->scan_step();
    return true;
}

void DisplayMatrix::scan_step() {
    // 1. Blank display via SIO output (OE=1) before shifting/switching rows to prevent ghosting.
    gpio_set_function(board::kPinMatrixOe, GPIO_FUNC_SIO);

    // 2. Shift 24 column bits + 8 trailing padding bits (LSB-first via software byte reversal).
    const uint32_t row_bits = front_buffer_[current_row_];
    const uint8_t tx[4] = {
        reverse_byte(static_cast<uint8_t>(row_bits & 0xFFu)),
        reverse_byte(static_cast<uint8_t>((row_bits >> 8) & 0xFFu)),
        reverse_byte(static_cast<uint8_t>((row_bits >> 16) & 0xFFu)),
        0x00,
    };
    spi_write_blocking(spi1, tx, sizeof(tx));

    // 3. Latch shifted data into the output stage.
    pulse_latch();

    // 4. Select row address (A0..A2).
    gpio_put(board::kPinMatrixRowA0, (current_row_ & 0x01u) ? 1 : 0);
    gpio_put(board::kPinMatrixRowA1, (current_row_ & 0x02u) ? 1 : 0);
    gpio_put(board::kPinMatrixRowA2, (current_row_ & 0x04u) ? 1 : 0);

    // 5. Enable output via PWM for this row's dwell interval (keep blanked when brightness == 0).
    if (brightness_ > 0) {
        gpio_set_function(board::kPinMatrixOe, GPIO_FUNC_PWM);
    }

    // 6. Advance to next row.
    current_row_ = static_cast<uint8_t>((current_row_ + 1u) & 0x07u);
}

}  // namespace drivers
