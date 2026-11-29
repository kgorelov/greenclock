#include "services/config_service.hpp"

#include <array>
#include <cstring>

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/flash.h"

namespace services {

namespace {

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

bool configs_equal(const AppConfig& a, const AppConfig& b) {
    return a.brightness_mode == b.brightness_mode &&
           a.manual_brightness == b.manual_brightness &&
           a.alarm0.enabled == b.alarm0.enabled &&
           a.alarm0.hour == b.alarm0.hour &&
           a.alarm0.minute == b.alarm0.minute &&
           a.alarm0.weekday_mask == b.alarm0.weekday_mask;
}

}  // namespace

bool ConfigService::load(AppConfig& out) {
    const auto* flash_ptr = reinterpret_cast<const uint8_t*>(XIP_BASE + kConfigFlashOffset);
    AppConfig loaded{};
    if (!deserialize_config(flash_ptr, FLASH_PAGE_SIZE, loaded)) {
        out = AppConfig{};
        last_saved_ = out;
        has_loaded_ = false;
        return false;
    }
    out = loaded;
    last_saved_ = loaded;
    has_loaded_ = true;
    return true;
}

bool ConfigService::save_if_changed(const AppConfig& cfg) {
    if (has_loaded_ && configs_equal(cfg, last_saved_)) {
        return true;
    }

    std::array<uint8_t, FLASH_PAGE_SIZE> page{};
    serialize_config(cfg, page);

    FlashWriteParams params{kConfigFlashOffset, page.data(), page.size()};
    const int rc = flash_safe_execute(&flash_write_callback, &params, 100);
    if (rc != PICO_OK) {
        return false;
    }

    last_saved_ = cfg;
    has_loaded_ = true;
    return true;
}

}  // namespace services
