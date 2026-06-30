#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/uart.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint32_t kUartBaudrate = 9'600;
inline constexpr uint8_t  kUartTxPin    = 0;
inline constexpr uint8_t  kUartRxPin    = 1;

void setup_hardware()
{
    stdio_init_all();

    uart_init(uart0, kUartBaudrate);

    gpio_set_function(kUartTxPin, GPIO_FUNC_UART);
    gpio_set_function(kUartRxPin, GPIO_FUNC_UART);

    gpio_pull_up(kUartTxPin);
    gpio_pull_up(kUartRxPin);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);

    printf("Starting LoRa (LLCC68) test...\n");

    auto last_send_time = to_ms_since_boot(get_absolute_time());

    while (true)
    {
        if (uart_is_readable(uart0))
        {
            printf(">>> Odebrano z PC: ");

            while (uart_is_readable(uart0))
            {
                char c = uart_getc(uart0);
                putchar(c);
            }
            printf("\n");
        }

        const auto current_time = to_ms_since_boot(get_absolute_time());
        if (current_time - last_send_time > 5'000)
        {
            const char* msg = "Hello PC, tu Pico 2 W!\r\n";
            uart_puts(uart0, msg);
            printf("<<< Wyslano do PC: Hello PC, tu Pico 2 W!\n");

            last_send_time = current_time;
        }

        sleep_ms(100);
    }

    return 0;
}
