#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "drivers/interfaces/i_config_store.hpp"

namespace tests {

/**
 * In-memory page-backed IConfigStore fake (initialized to 0xFF like erased flash).
 */
class MemoryConfigStore final : public drivers::IConfigStore {
public:
    MemoryConfigStore() { page_.fill(0xFFu); }

    bool read_page(uint8_t* dst, size_t len) const override {
        if (!read_ok_ || dst == nullptr || len == 0 || len > page_.size()) {
            return false;
        }
        std::memcpy(dst, page_.data(), len);
        return true;
    }

    bool write_page(const uint8_t* src, size_t len) override {
        if (!write_ok_ || src == nullptr || len == 0 || len > page_.size()) {
            return false;
        }
        page_.fill(0xFFu);
        std::memcpy(page_.data(), src, len);
        ++write_count_;
        return true;
    }

    void reset_erased() {
        page_.fill(0xFFu);
        write_count_ = 0;
    }

    void set_faults(bool read_ok, bool write_ok) {
        read_ok_ = read_ok;
        write_ok_ = write_ok;
    }

    size_t write_count() const { return write_count_; }
    const std::array<uint8_t, kPageSize>& raw_page() const { return page_; }

private:
    std::array<uint8_t, kPageSize> page_{};
    bool read_ok_ = true;
    bool write_ok_ = true;
    size_t write_count_ = 0;
};

}  // namespace tests
