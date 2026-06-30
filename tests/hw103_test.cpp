#include <hardware/adc.h>
#include <hardware/gpio.h>
#include <pico/stdio.h>
#include <pico/time.h>
#include <pico/types.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint8_t kSensorPowerPin = 22;
inline constexpr uint8_t kSensorAdcPin   = 26;
inline constexpr uint8_t kAdcChannel     = 0;

inline constexpr float kDryValue = 3500.0F;
inline constexpr float kWetValue = 1500.0F;

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kSensorPowerPin);
    gpio_set_dir(kSensorPowerPin, GPIO_OUT);

    adc_init();
    adc_gpio_init(kSensorAdcPin);
    adc_select_input(kAdcChannel);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);
    printf("Start soil moisture sensor test...\n");

    while (true)
    {
        gpio_put(kSensorPowerPin, true);
        sleep_ms(200);
        const auto raw_value   = adc_read();
        const auto value_float = static_cast<float>(raw_value);
        gpio_put(kSensorPowerPin, false);

        const auto voltage = value_float * 3.3F / (1 << 12);

        auto percentage = 100.0F * (1.0F - (value_float - kWetValue) / (kDryValue - kWetValue));
        percentage      = std::max<float>(percentage, 0);
        percentage      = std::min<float>(percentage, 100);

        printf("ADC Raw: %4d | Voltage: %.2f V | Humidity: %.1f%%\n", raw_value, voltage, percentage);

        sleep_ms(1'000);
    }

    return 0;
}
