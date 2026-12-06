#include "app/system_runtime.hpp"

namespace app {

namespace {

constexpr uint64_t kLedToggleIntervalUs = 500'000;
constexpr uint64_t kAlarmLedToggleIntervalUs = 150'000;

}  // namespace

SystemRuntime::SystemRuntime(board::Board& board,
                             drivers::DisplayMatrix& display,
                             drivers::Buttons& buttons,
                             drivers::PwmPiezoDriver& piezo,
                             drivers::LightSensor& light_sensor,
                             drivers::IRtc& rtc,
                             drivers::IConfigStore& config_store,
                             services::ITtyIo& tty_io,
                             const char* firmware_name,
                             const char* firmware_version)
    : board_(board),
      display_(display),
      buttons_(buttons),
      piezo_(piezo),
      light_sensor_(light_sensor),
      clock_service_(rtc),
      sound_service_(piezo),
      alarm_service_(sound_service_),
      brightness_service_(light_sensor),
      config_service_(config_store),
      settings_coordinator_(brightness_service_,
                            sound_service_,
                            alarm_service_,
                            night_mode_service_,
                            config_service_,
                            app_config_),
      canvas_(display),
      screen_router_({
          clock_service_,
          alarm_service_,
          brightness_service_,
          sound_service_,
          night_mode_service_,
          temp_history_service_,
          settings_coordinator_,
          app_config_,
          &loop_freq_,
      }),
      input_router_(alarm_service_, night_mode_service_, screen_router_),
      tty_cli_({
          tty_io,
          clock_service_,
          alarm_service_,
          brightness_service_,
          sound_service_,
          night_mode_service_,
          settings_coordinator_,
          app_config_,
          &SystemRuntime::on_inject_button,
          this,
          &SystemRuntime::on_ui_changed,
          this,
          firmware_name,
          firmware_version,
          nullptr,
          &SystemRuntime::on_get_stats,
          this,
          &SystemRuntime::on_set_smps_mode,
          this,
      }) {}

void SystemRuntime::on_inject_button(void* user_data, const drivers::ButtonEvent& event) {
    static_cast<SystemRuntime*>(user_data)->buttons_.inject_event(event);
}

void SystemRuntime::on_ui_changed(void* user_data) {
    static_cast<SystemRuntime*>(user_data)->screen_router_.mark_dirty();
}

bool SystemRuntime::on_get_stats(void* user_data, cli::RuntimeStats& out) {
    const auto* self = static_cast<const SystemRuntime*>(user_data);
    out.avg_1m_millihz = self->loop_freq_.avg_millihz();
    out.recent_1s_millihz = self->loop_freq_.recent_1s_millihz();
    out.window_seconds = self->loop_freq_.window_seconds();
    out.total_ticks = self->loop_freq_.total_ticks();
    out.next_sleep_us = self->next_wakeup_interval_us();
    out.brightness = self->applied_brightness_;
    out.scan_running = self->display_.is_scan_running();
    out.night_blanked = self->night_mode_service_.is_screen_blanked();
    out.sound_playing = self->sound_service_.is_playing();
    out.buttons_active = self->buttons_.has_active_state();
    out.usb_connected = self->board_.is_usb_serial_connected();
    out.smps_pwm = self->board_.is_smps_pwm_mode();
    return true;
}

bool SystemRuntime::on_set_smps_mode(void* user_data, bool pwm) {
    static_cast<SystemRuntime*>(user_data)->board_.set_smps_pwm_mode(pwm);
    return true;
}

void SystemRuntime::init(uint64_t now_us) {
    board_.init();
    display_.begin();
    buttons_.begin();
    piezo_.init();
    light_sensor_.begin();
    clock_service_.init(now_us);
    settings_coordinator_.load_and_apply();

    drivers::DateTime init_dt{};
    const bool init_valid = clock_service_.get_time(init_dt);
    night_mode_service_.process(init_valid ? &init_dt : nullptr, now_us);
    settings_coordinator_.sync_ui_mute();

    brightness_service_.process(now_us, night_mode_service_.brightness_state());
    applied_brightness_ = brightness_service_.current_level();
    display_.set_brightness(applied_brightness_);

    screen_router_.on_enter();
    last_led_toggle_us_ = now_us;
}

void SystemRuntime::tick(uint64_t now_us) {
    loop_freq_.record_tick(now_us);
    poll_usb_cli(now_us);
    poll_buttons(now_us);
    update_services(now_us);
    update_display_brightness(now_us);
    update_ui_and_led(now_us);
}

uint64_t SystemRuntime::next_wakeup_interval_us() const {
    if (display_.is_scan_running()) {
        return 0;  // Display matrix 1 kHz timer wakes the main loop every 1 ms.
    }
    if (sound_service_.is_playing()) {
        return 2'000;
    }
    if (buttons_.has_active_state()) {
        return 5'000;
    }
    return 1'000'000;  // Blanked and idle: sleep up to 1 s between invariant/RTC checks.
}

void SystemRuntime::poll_usb_cli(uint64_t now_us) {
    const bool usb_connected = board_.is_usb_serial_connected();
    if (usb_connected && !was_usb_connected_) {
        board_.print_boot_banner();
        tty_cli_.print_prompt();
    }
    was_usb_connected_ = usb_connected;

    if (usb_connected) {
        tty_cli_.process(now_us);
    }
}

void SystemRuntime::poll_buttons(uint64_t now_us) {
    buttons_.poll(now_us);
    drivers::ButtonEvent event{};
    while (buttons_.pop_event(event)) {
        input_router_.handle_event(event);
    }
}

void SystemRuntime::update_services(uint64_t now_us) {
    clock_service_.process(now_us);

    drivers::DateTime now_dt{};
    const bool time_valid = clock_service_.get_time(now_dt);
    float temp_c = 0.0f;
    const bool temp_valid = clock_service_.get_temperature_c(temp_c);

    night_mode_service_.process(time_valid ? &now_dt : nullptr, now_us);
    temp_history_service_.process(time_valid ? &now_dt : nullptr, temp_valid, temp_c, now_us);
    alarm_service_.process(time_valid ? &now_dt : nullptr, now_us, night_mode_service_.is_quiet_active());
    if (alarm_service_.is_ringing() && night_mode_service_.is_screen_blanked()) {
        night_mode_service_.wake_on_button(now_us);
    }
    settings_coordinator_.sync_ui_mute();
    sound_service_.process(now_us);
}

void SystemRuntime::update_display_brightness(uint64_t now_us) {
    brightness_service_.process(now_us, night_mode_service_.brightness_state());
    const uint8_t target_brightness = brightness_service_.current_level();
    if (target_brightness != applied_brightness_) {
        applied_brightness_ = target_brightness;
        display_.set_brightness(applied_brightness_);
    }
}

void SystemRuntime::update_ui_and_led(uint64_t now_us) {
    screen_router_.process(now_us);
    if (screen_router_.needs_render()) {
        screen_router_.render(canvas_);
    }
    display_.present_if_dirty();

    if (night_mode_service_.is_screen_blanked()) {
        if (led_on_) {
            led_on_ = false;
            board_.set_status_led(false);
        }
        return;
    }

    const uint64_t led_interval_us =
        alarm_service_.is_ringing() ? kAlarmLedToggleIntervalUs : kLedToggleIntervalUs;
    if ((now_us - last_led_toggle_us_) >= led_interval_us) {
        last_led_toggle_us_ = now_us;
        led_on_ = !led_on_;
        board_.set_status_led(led_on_);
    }
}

}  // namespace app
