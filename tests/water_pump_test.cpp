#include <hardware/gpio.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint8_t kTransistorBasePin = 2;

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kTransistorBasePin);
    gpio_set_dir(kTransistorBasePin, GPIO_OUT);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);
    printf("Starting water pump test...\n");

    while (true)
    {
        printf("Turning water pump ON...\n");
        gpio_put(kTransistorBasePin, true);
        sleep_ms(3'000);
        printf("Turning water pump OFF...\n");
        gpio_put(kTransistorBasePin, false);
        sleep_ms(3'000);
    }

    return 0;
}
