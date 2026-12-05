#include "drivers/flash_config_store.hpp"

#include <array>
#include <cstring>

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/flash.h"

namespace drivers {

namespace {

static_assert(FLASH_PAGE_SIZE == IConfigStore::kPageSize, "Unexpected RP2040 FLASH_PAGE_SIZE");

constexpr uint32_t kConfigFlashOffset = PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE;

struct FlashWriteParams {
    uint32_t offset;
    const uint8_t* page_data;
    size_t page_size;
};

void flash_write_callback(void* param) {
    const auto* p = static_cast<const FlashWriteParams*>(param);
    flash_range_erase(p->offset, FLASH_SECTOR_SIZE);
    flash_range_program(p->offset, p->page_data, p->page_size);
}

}  // namespace

bool FlashConfigStore::read_page(uint8_t* dst, size_t len) const {
    if (dst == nullptr || len == 0 || len > FLASH_PAGE_SIZE) {
        return false;
    }
    const auto* flash_ptr = reinterpret_cast<const uint8_t*>(XIP_BASE + kConfigFlashOffset);
    std::memcpy(dst, flash_ptr, len);
    return true;
}

bool FlashConfigStore::write_page(const uint8_t* src, size_t len) {
    if (src == nullptr || len == 0 || len > FLASH_PAGE_SIZE) {
        return false;
    }

    std::array<uint8_t, FLASH_PAGE_SIZE> page{};
    page.fill(0xFFu);
    std::memcpy(page.data(), src, len);

    FlashWriteParams params{kConfigFlashOffset, page.data(), page.size()};
    const int rc = flash_safe_execute(&flash_write_callback, &params, 100);
    return rc == PICO_OK;
}

}  // namespace drivers
