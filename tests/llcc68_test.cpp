#include <hardware/gpio.h>
#include <hardware/uart.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint32_t kUartBaudrate = 9'600;
inline constexpr uint8_t  kUartTxPin    = 0;
inline constexpr uint8_t  kUartRxPin    = 1;
inline constexpr uint8_t  kMode0Pin     = 10;
inline constexpr uint8_t  kMode1Pin     = 11;
inline constexpr uint8_t  kAuxPin       = 12;

inline constexpr uint32_t kAuxTimeoutMs   = 1'000;
inline constexpr uint32_t kReplyTimeoutMs = 1'000;

void flush_uart_rx()
{
    while (uart_is_readable(uart0))
    {
        static_cast<void>(uart_getc(uart0));
    }
}

bool wait_for_aux()
{
    const auto timeout = make_timeout_time_ms(kAuxTimeoutMs);
    while (not gpio_get(kAuxPin))
    {
        if (time_reached(timeout))
        {
            return false;
        }

        tight_loop_contents();
    }

    return true;
}

bool set_module_mode(const bool mode1, const bool mode0)
{
    constexpr uint32_t mode_mask = (1U << kMode0Pin) | (1U << kMode1Pin);
    const uint32_t     values    = (mode0 ? (1U << kMode0Pin) : 0U) | (mode1 ? (1U << kMode1Pin) : 0U);

    gpio_put_masked(mode_mask, values);
    sleep_ms(50);

    if (not wait_for_aux())
    {
        return false;
    }

    sleep_ms(20);
    return true;
}

bool configure_e220()
{
    // E220 configuration mode: M1=1, M0=1; UART is always 9600 8N1.
    if (not set_module_mode(true, true))
    {
        printf("E220 AUX did not become ready in configuration mode.\n");
        static_cast<void>(set_module_mode(false, false));
        return false;
    }

    // Temporary configuration: address 0, 9600 8N1, 2.4 kbps,
    // 200-byte packets, 433.125 MHz, transparent mode, key 0, 22 dBm.
    constexpr std::array<uint8_t, 11> command{0xC2, 0x00, 0x08, 0x00, 0x00, 0x62, 0x00, 0x17, 0x03, 0x00, 0x00};
    constexpr std::array<uint8_t, 11>
        expected_response{0xC1, 0x00, 0x08, 0x00, 0x00, 0x62, 0x00, 0x17, 0x03, 0x00, 0x00};

    flush_uart_rx();
    uart_write_blocking(uart0, command.data(), command.size());
    uart_tx_wait_blocking(uart0);

    std::array<uint8_t, expected_response.size()> response{};
    std::size_t                                   received{};
    const auto                                    timeout = make_timeout_time_ms(kReplyTimeoutMs);
    while (received < response.size() and not time_reached(timeout))
    {
        if (uart_is_readable(uart0))
        {
            response[received++] = uart_getc(uart0);
        }
    }

    const bool configured = received == response.size() and response == expected_response;
    if (not configured)
    {
        printf("E220 returned an invalid configuration response (%u byte(s)).\n", static_cast<unsigned int>(received));
    }

    const auto transmission_mode_ready = set_module_mode(false, false);
    flush_uart_rx();

    if (not transmission_mode_ready)
    {
        printf("E220 AUX did not become ready in transmission mode.\n");
    }

    return configured and transmission_mode_ready;
}

void setup_hardware()
{
    stdio_init_all();

    gpio_init(kMode0Pin);
    gpio_init(kMode1Pin);
    gpio_put(kMode0Pin, false);
    gpio_put(kMode1Pin, false);
    gpio_set_dir(kMode0Pin, GPIO_OUT);
    gpio_set_dir(kMode1Pin, GPIO_OUT);

    gpio_init(kAuxPin);
    gpio_set_dir(kAuxPin, GPIO_IN);
    gpio_pull_up(kAuxPin);

    uart_init(uart0, kUartBaudrate);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(uart0, false, false);
    gpio_set_function(kUartTxPin, GPIO_FUNC_UART);
    gpio_set_function(kUartRxPin, GPIO_FUNC_UART);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);

    printf("Starting LoRa (E220-400T22D / LLCC68) test...\n");

    if (configure_e220())
    {
        printf("E220 configured: 433.125 MHz, 2.4 kbps, 200 B, transparent mode, key 0, 22 dBm.\n");
    }
    else
    {
        printf("WARNING: E220 configuration was not verified; continuing in transmission mode.\n");
    }

    auto last_send_time = to_ms_since_boot(get_absolute_time());

    while (true)
    {
        if (uart_is_readable(uart0))
        {
            printf(">>> Received from PC: ");
            while (uart_is_readable(uart0))
            {
                putchar(uart_getc(uart0));
            }
            printf("\n");
        }

        const auto current_time = to_ms_since_boot(get_absolute_time());
        if (current_time - last_send_time >= 5'000)
        {
            uart_puts(uart0, "Hello PC, tu Pico 2 W!\r\n");
            printf("<<< Sent to PC: Hello PC, tu Pico 2 W!\n");
            last_send_time = current_time;
        }

        sleep_ms(100);
    }
}
