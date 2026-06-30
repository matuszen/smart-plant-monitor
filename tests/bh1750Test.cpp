#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/structs/io_bank0.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>

namespace
{

inline constexpr i2c_inst_t* kI2cPort   = i2c0;
inline constexpr uint32_t    kI2cBaud   = 400'000;
inline constexpr uint8_t     kI2cSdaPin = 4;
inline constexpr uint8_t     kI2cSclPin = 5;

inline constexpr uint8_t kBh1750Addr = 0x23;

inline constexpr uint8_t kBh1750PowerOn               = 0x01;
inline constexpr uint8_t kBh1750Reset                 = 0x07;
inline constexpr uint8_t kBh1750ContinuousHighResMode = 0x10;

inline constexpr float kCorrectionFactor = 1.0F;

void setup_hardware()
{
    stdio_init_all();

    i2c_init(kI2cPort, kI2cBaud);

    gpio_set_function(kI2cSdaPin, GPIO_FUNC_I2C);
    gpio_set_function(kI2cSclPin, GPIO_FUNC_I2C);

    gpio_pull_up(kI2cSdaPin);
    gpio_pull_up(kI2cSclPin);
}

void bh1750_init()
{
    auto buffer = std::make_unique<uint8_t>();

    *buffer = kBh1750PowerOn;
    i2c_write_blocking(kI2cPort, kBh1750Addr, buffer.get(), 1, false);

    *buffer = kBh1750ContinuousHighResMode;
    i2c_write_blocking(kI2cPort, kBh1750Addr, buffer.get(), 1, false);

    sleep_ms(200);
}

float bh1750_read_lux()
{
    std::array<uint8_t, 2> buffer{};

    const auto count = i2c_read_blocking(kI2cPort, kBh1750Addr, buffer.data(), 2, false);
    if (count != 2)
    {
        printf("Error reading I2C!\n");
        return -1.0F;
    }

    const auto val = (static_cast<uint16_t>(buffer[0]) << 8) | buffer[1];
    return (static_cast<float>(val) / 1.2F) * kCorrectionFactor;
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);
    bh1750_init();
    printf("Starting light sensor test...\n");

    while (true)
    {
        const auto lux = bh1750_read_lux();
        if (lux >= 0.0F)
        {
            printf("Light intensity: %.2f lux\n", lux);
        }
        sleep_ms(1'000);
    }

    return 0;
}
