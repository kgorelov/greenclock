#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "domain/app_config.hpp"
#include "domain/math_utils.hpp"
#include "domain/string_utils.hpp"
#include "domain/temperature.hpp"
#include "domain/time_types.hpp"
#include "fakes/memory_config_store.hpp"
#include "services/config_service.hpp"

namespace {

void test_math_utils() {
    static_assert(domain::wrap_range(24, 0, 23) == 0);
    static_assert(domain::wrap_range(-1, 0, 23) == 23);
    static_assert(domain::wrap_range(12, 1, 12) == 12);
    static_assert(domain::wrap_range(13, 1, 12) == 1);
    static_assert(domain::wrap_range(0, 1, 12) == 12);

    static_assert(domain::linear_ramp(100, 200, 0, 100) == 100);
    static_assert(domain::linear_ramp(100, 200, 50, 100) == 150);
    static_assert(domain::linear_ramp(100, 200, 100, 100) == 200);
    static_assert(domain::linear_ramp(200, 100, 25, 100) == 175);
    static_assert(domain::linear_ramp(100, 200, 150, 100) == 200);
    static_assert(domain::linear_ramp(100, 200, 10, 0) == 200);
}

void test_string_utils() {
    assert(domain::trim("  hello \t ") == "hello");
    assert(domain::trim("   ") == "");

    assert(domain::eq_ci("Auto", "auto"));
    assert(!domain::eq_ci("Auto", "aut"));
    assert(domain::starts_with_ci("fahrenheit", "FAH"));
    assert(!domain::starts_with_ci("fa", "fahrenheit"));

    bool b = false;
    assert(domain::parse_bool("on", b) && b);
    assert(domain::parse_bool("TRUE", b) && b);
    assert(domain::parse_bool("1", b) && b);
    assert(domain::parse_bool("y", b) && b);
    assert(domain::parse_bool("off", b) && !b);
    assert(domain::parse_bool("of", b) && !b);
    assert(domain::parse_bool("0", b) && !b);
    assert(!domain::parse_bool("o", b));
    assert(!domain::parse_bool("", b));
    assert(!domain::parse_bool("maybe", b));

    uint16_t u = 0;
    assert(domain::parse_u16_range("2400", 200, 50000, u) && u == 2400);
    assert(!domain::parse_u16_range("199", 200, 50000, u));
    assert(!domain::parse_u16_range("2400x", 200, 50000, u));
    assert(!domain::parse_u16_range("", 200, 50000, u));

    uint8_t pct = 0;
    assert(domain::parse_percent_step("70%", pct) && pct == 70);
    assert(domain::parse_percent_step("100", pct) && pct == 100);
    assert(!domain::parse_percent_step("55", pct));
    assert(!domain::parse_percent_step("0", pct));

    int hh = 0, mm = 0, ss = 0;
    bool has_sec = false;
    assert(domain::parse_hhmm("07:15", hh, mm) && hh == 7 && mm == 15);
    assert(!domain::parse_hhmm("07:15:30", hh, mm));
    assert(domain::parse_hhmm_or_hhmmss("18:45:10", hh, mm, ss, has_sec) &&
           has_sec && hh == 18 && mm == 45 && ss == 10);
    assert(!domain::parse_hhmm_or_hhmmss("24:00", hh, mm, ss, has_sec));
    assert(!domain::parse_hhmm_or_hhmmss("12:30abc", hh, mm, ss, has_sec));
}

void test_temperature_and_time_types() {
    assert(std::fabs(domain::celsius_to_fahrenheit(0.0f) - 32.0f) < 0.001f);
    assert(std::fabs(domain::celsius_to_fahrenheit(100.0f) - 212.0f) < 0.001f);
    assert(domain::temp_unit_char(domain::TempUnit::Celsius) == 'C');
    assert(domain::temp_unit_char(domain::TempUnit::Fahrenheit) == 'F');

    char buf[16]{};
    const int x_c = domain::format_temperature_display(23.46f, domain::TempUnit::Celsius, buf, sizeof(buf));
    assert(x_c == 0 && std::strcmp(buf, "23.5C") == 0);
    const int x_f = domain::format_temperature_display(20.0f, domain::TempUnit::Fahrenheit, buf, sizeof(buf));
    assert(x_f == 3 && std::strcmp(buf, "68F") == 0);

    static_assert(domain::to_12h(0).hour == 12 && !domain::to_12h(0).is_pm);
    static_assert(domain::to_12h(12).hour == 12 && domain::to_12h(12).is_pm);
    static_assert(domain::to_12h(19).hour == 7 && domain::to_12h(19).is_pm);

    const domain::DateTime dt{2026, 12, 4, 5, 7, 30, 0};
    domain::HourKey hk{};
    assert(!hk.matches(dt));
    hk.set_from(dt);
    assert(hk.matches(dt));

    domain::MinuteKey mk{};
    assert(!mk.matches(dt));
    mk.set_from(dt);
    assert(mk.matches(dt));

    uint8_t mask = 0;
    assert(domain::weekday_mask::parse_preset("weekdays", mask) && mask == domain::weekday_mask::kWeekdays);
    assert(!domain::weekday_mask::parse_preset("week", mask));
    assert(!domain::weekday_mask::parse_preset("", mask));
    assert(domain::weekday_mask::cycle_preset(domain::weekday_mask::kAll, 1) == domain::weekday_mask::kWeekdays);
    assert(domain::weekday_mask::cycle_preset(domain::weekday_mask::kWeekdays, 1) == domain::weekday_mask::kWeekends);
    assert(domain::weekday_mask::cycle_preset(domain::weekday_mask::kWeekends, 1) == domain::weekday_mask::kAll);
}

void test_app_config_and_config_service() {
    domain::AppConfig a{};
    domain::AppConfig b{};
    assert(a.is_valid());
    assert(a == b);

    b.alarm0.minute = 15;
    assert(a != b);

    domain::AppConfig bad{};
    bad.brightness_percent = 55;
    assert(!bad.is_valid());

    bad = domain::AppConfig{};
    bad.night_mode.start_hour = 24;
    assert(!bad.is_valid());

    bad = domain::AppConfig{};
    bad.alarm0.weekday_mask = 0;
    assert(!bad.is_valid());

    tests::MemoryConfigStore store;
    services::ConfigService svc(store);
    domain::AppConfig loaded{};
    assert(!svc.load(loaded));
    assert(loaded == domain::AppConfig{});

    assert(svc.save_if_changed(b));
    assert(store.write_count() == 1);
    assert(svc.save_if_changed(b));
    assert(store.write_count() == 1);  // No-op when unchanged

    services::ConfigService svc2(store);
    domain::AppConfig reloaded{};
    assert(svc2.load(reloaded));
    assert(reloaded == b);
}

}  // namespace

int main() {
    test_math_utils();
    test_string_utils();
    test_temperature_and_time_types();
    test_app_config_and_config_service();

    std::printf("All domain utils tests passed.\n");
    return 0;
}
