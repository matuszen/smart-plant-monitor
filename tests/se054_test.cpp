#include <hardware/gpio.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint8_t kHallPowerPin  = 0;
inline constexpr uint8_t kHallSignalPin = 1;

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kHallPowerPin);
    gpio_set_dir(kHallPowerPin, GPIO_OUT);
    gpio_put(kHallPowerPin, true);

    gpio_init(kHallSignalPin);
    gpio_set_dir(kHallSignalPin, GPIO_IN);
    gpio_pull_up(kHallSignalPin);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);
    printf("Start hall sensor test...\n");

    while (true)
    {
        const auto is_magnet_detected = not gpio_get(kHallSignalPin);

        if (is_magnet_detected)
        {
            printf("Magnet detected (Signal LOW)\n");
        }
        else
        {
            printf("No magnetic field (Signal HIGH)\n");
        }

        sleep_ms(1'000);
    }

    return 0;
}
