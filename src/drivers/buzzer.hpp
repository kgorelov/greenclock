#pragma once

namespace drivers {

class IBuzzer {
public:
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual ~IBuzzer() = default;
};

/**
 * Non-blocking driver for the active DC piezo buzzer on GP14.
 */
class Buzzer final : public IBuzzer {
public:
    void begin();
    void start() override;
    void stop() override;
    bool is_active() const { return active_; }

private:
    bool active_ = false;
};

}  // namespace drivers
