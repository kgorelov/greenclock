#pragma once

#include <cstddef>
#include <cstdint>

#include "drivers/interfaces/i_config_store.hpp"

namespace drivers {

/**
 * RP2040 flash-backed implementation of IConfigStore using the final 4 KB
 * flash sector and flash_safe_execute().
 */
class FlashConfigStore final : public IConfigStore {
public:
    bool read_page(uint8_t* dst, size_t len) const override;
    bool write_page(const uint8_t* src, size_t len) override;
};

}  // namespace drivers
