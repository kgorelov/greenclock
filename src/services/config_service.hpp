#pragma once

#include "drivers/interfaces/i_config_store.hpp"
#include "services/config_codec.hpp"

namespace services {

/**
 * Persists versioned application configuration via an IConfigStore backend.
 * Writes only on explicit changes.
 */
class ConfigService {
public:
    explicit ConfigService(drivers::IConfigStore& store);

    bool load(AppConfig& out);
    bool save_if_changed(const AppConfig& cfg);

private:
    drivers::IConfigStore& store_;
    bool has_loaded_ = false;
    AppConfig last_saved_{};
};

}  // namespace services
