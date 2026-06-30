#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/structs/io_bank0.h>
#include <pico/error.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>

namespace
{

inline constexpr i2c_inst_t* kI2cPort = i2c1;
inline constexpr uint32_t    kI2cBaud = 100'000;
inline constexpr uint8_t     kPinSda  = 18;
inline constexpr uint8_t     kPinScl  = 19;

inline constexpr uint8_t kAddrLow  = 0x77;
inline constexpr uint8_t kAddrHigh = 0x78;

inline constexpr uint8_t kPinSensorPower = 14;

inline constexpr uint8_t kThreshold = 100;

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kPinSensorPower);
    gpio_set_dir(kPinSensorPower, GPIO_OUT);
    gpio_put(kPinSensorPower, true);

    i2c_init(kI2cPort, kI2cBaud);
    gpio_set_function(kPinSda, GPIO_FUNC_I2C);
    gpio_set_function(kPinScl, GPIO_FUNC_I2C);

    gpio_pull_up(kPinSda);
    gpio_pull_up(kPinScl);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(3'000);
    printf("Starting water level sensor test..\n");

    std::array<uint8_t, 20> sensor_data{};

    while (true)
    {
        std::ranges::fill(sensor_data, 0);
        sleep_ms(2'000);

        const auto ret_low = i2c_read_blocking(kI2cPort, kAddrLow, sensor_data.data(), 8, false);
        const auto ret_high =
            i2c_read_blocking(kI2cPort, kAddrHigh, std::span(sensor_data).subspan(8, 12).data(), 12, false);

        if (ret_low == PICO_ERROR_GENERIC and ret_high == PICO_ERROR_GENERIC)
        {
            printf("I2C error: Sensor did not respond (check power/delay).\n");
            continue;
        }

        const auto active_sections =
            std::ranges::count_if(sensor_data, [&](uint8_t i) -> bool { return i > kThreshold; });
        const auto level_in_cm = active_sections * 0.5F;

        printf("Level: %5.1f cm |", level_in_cm);
        for (int i = 0; i < 20; ++i)
        {
            printf(i < active_sections ? "#" : ".");
        }
        printf("|\n");
    }
    return 0;
}
