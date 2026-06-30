#include <hardware/gpio.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint8_t kButtonPin     = 0;
inline constexpr uint8_t kLedStatusPin  = 1;
inline constexpr uint8_t kLedNetworkPin = 3;
inline constexpr uint8_t kLedErrorPin   = 7;

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kLedStatusPin);
    gpio_init(kLedNetworkPin);
    gpio_init(kLedErrorPin);

    gpio_set_dir(kLedStatusPin, GPIO_OUT);
    gpio_set_dir(kLedNetworkPin, GPIO_OUT);
    gpio_set_dir(kLedErrorPin, GPIO_OUT);

    gpio_init(kButtonPin);
    gpio_set_dir(kButtonPin, GPIO_IN);

    gpio_pull_down(kButtonPin);
}

}  // namespace

int main()
{
    setup_hardware();

    printf("Starting up test...\n");
    sleep_ms(5'000);

    while (true)
    {
        const auto button_state = gpio_get(kButtonPin);

        if (button_state)
        {
            printf("Button pressed\n");
            gpio_put(kLedStatusPin, true);
            sleep_ms(300);
            gpio_put(kLedStatusPin, false);
            sleep_ms(300);
            gpio_put(kLedNetworkPin, true);
            sleep_ms(300);
            gpio_put(kLedNetworkPin, false);
            sleep_ms(300);
            gpio_put(kLedErrorPin, true);
            sleep_ms(300);
            gpio_put(kLedErrorPin, false);
        }

        sleep_ms(10);
    }
}
