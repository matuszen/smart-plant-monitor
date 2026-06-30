#include "app/tasks/led_task.hpp"

#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <pico/stdlib.h>
#include <projdefs.h>
#include <task.h>

#include <cstdint>

#include "app/context.hpp"
#include "config/config.hpp"
#include "utils/common.hpp"

void led_task(void* const params)
{
    auto* ctx = static_cast<AppContext*>(params);

    bool     network_on          = false;
    uint32_t last_network_toggle = 0;

    constexpr uint32_t connect_blink_ms   = 400;
    constexpr uint32_t provision_blink_ms = 150;
    constexpr uint32_t connected_blink_ms = 1000;

    while (true)
    {
        const auto now = utils::get_time_since_boot();
        const auto led = ctx->read_led_state();

        gpio_put(config::kLedStatusPin, led.activity);

        switch (led.network)
        {
            case NetworkLedState::MqttConnected:
                network_on = true;
                break;
            case NetworkLedState::Connected:
                if ((now - last_network_toggle) >= connected_blink_ms)
                {
                    network_on          = not network_on;
                    last_network_toggle = now;
                }
                break;
            case NetworkLedState::Provisioning:
                if ((now - last_network_toggle) >= provision_blink_ms)
                {
                    network_on          = not network_on;
                    last_network_toggle = now;
                }
                break;
            case NetworkLedState::Connecting:
                if ((now - last_network_toggle) >= connect_blink_ms)
                {
                    network_on          = not network_on;
                    last_network_toggle = now;
                }
                break;
            case NetworkLedState::Off:
            default:
                network_on = false;
                break;
        }
        gpio_put(config::kLedNetworkPin, network_on);
        gpio_put(config::kLedErrorPin, led.is_error());

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
