#pragma once

#include <cstddef>
#include <cstdint>

namespace drivers {

/**
 * Hardware-independent non-volatile page storage interface for AppConfig.
 */
class IConfigStore {
public:
    static constexpr size_t kPageSize = 256;

    virtual bool read_page(uint8_t* dst, size_t len) const = 0;
    virtual bool write_page(const uint8_t* src, size_t len) = 0;
    virtual ~IConfigStore() = default;
};

}  // namespace drivers
