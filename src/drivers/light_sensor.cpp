#include "drivers/light_sensor.hpp"

#include "board_pico_clock_green.hpp"
#include "hardware/adc.h"

namespace drivers {

void LightSensor::begin() {
    adc_init();
    adc_gpio_init(board::kPinLdrAdc);
}

bool LightSensor::read_raw(uint16_t& value) {
    adc_select_input(board::kLdrAdcChannel);
    value = adc_read();
    return true;
}

}  // namespace drivers
