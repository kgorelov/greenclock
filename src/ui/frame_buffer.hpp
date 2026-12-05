#pragma once

#include <cstddef>
#include <cstdint>

#include "drivers/interfaces/i_display_matrix.hpp"

namespace ui {

/**
 * Compact 32-byte in-memory framebuffer implementing IDisplayMatrix for
 * flicker-free dirty diffing and host-side UI testing.
 */
class FrameBuffer final : public drivers::IDisplayMatrix {
public:
    void clear() override { rows_.fill(0); }

    void set_pixel(int x, int y, bool on) override {
        if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
            return;
        }
        const uint32_t mask = 1u << static_cast<unsigned>(x);
        if (on) {
            rows_[static_cast<size_t>(y)] |= mask;
        } else {
            rows_[static_cast<size_t>(y)] &= ~mask;
        }
    }

    void set_row(int y, uint32_t bits) override {
        if (y < 0 || y >= kHeight) {
            return;
        }
        rows_[static_cast<size_t>(y)] = bits & 0x00FFFFFFu;
    }

    bool pixel(int x, int y) const {
        if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
            return false;
        }
        return (rows_[static_cast<size_t>(y)] & (1u << static_cast<unsigned>(x))) != 0;
    }

    const Framebuffer& rows() const { return rows_; }

    bool operator==(const FrameBuffer& other) const { return rows_ == other.rows_; }
    bool operator!=(const FrameBuffer& other) const { return rows_ != other.rows_; }

private:
    Framebuffer rows_{};
};

}  // namespace ui
