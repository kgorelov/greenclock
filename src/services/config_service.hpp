#pragma once

#include "services/config_codec.hpp"

namespace services {

/**
 * Persists versioned application configuration in the final 4 KB sector of
 * RP2040 flash using flash_safe_execute(). Writes only on explicit changes.
 */
class ConfigService {
public:
    bool load(AppConfig& out);
    bool save_if_changed(const AppConfig& cfg);

private:
    bool has_loaded_ = false;
    AppConfig last_saved_{};
};

}  // namespace services
