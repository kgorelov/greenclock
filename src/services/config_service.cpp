#include "services/config_service.hpp"

#include <array>

namespace services {

ConfigService::ConfigService(drivers::IConfigStore& store) : store_(store) {}

bool ConfigService::load(AppConfig& out) {
    std::array<uint8_t, drivers::IConfigStore::kPageSize> page{};
    AppConfig loaded{};
    if (!store_.read_page(page.data(), page.size()) ||
        !deserialize_config(page.data(), page.size(), loaded)) {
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
    if (has_loaded_ && cfg == last_saved_) {
        return true;
    }

    std::array<uint8_t, drivers::IConfigStore::kPageSize> page{};
    serialize_config(cfg, page);

    if (!store_.write_page(page.data(), page.size())) {
        return false;
    }

    last_saved_ = cfg;
    has_loaded_ = true;
    return true;
}

}  // namespace services
