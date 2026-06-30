#include "app/tasks/wifi_task.hpp"

#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <hardware/watchdog.h>
#include <pico/stdlib.h>
#include <projdefs.h>
#include <task.h>

#include <cstdint>
#include <cstdio>

#include "app/context.hpp"
#include "config/config.hpp"
#include "utils/common.hpp"
#include "utils/flash_manager.hpp"
#include "utils/types.hpp"

namespace
{

void blink_error_async(const uint8_t times, const TickType_t on_ticks, const TickType_t off_ticks)
{
    for (uint8_t i = 0; i < times; ++i)
    {
        gpio_put(config::kLedErrorPin, true);
        vTaskDelay(on_ticks);
        gpio_put(config::kLedErrorPin, false);
        vTaskDelay(off_ticks);
    }
}

void process_wifi_command(const WifiCommand cmd, WifiTaskContext* const wifi_ctx, bool& connected)
{
    auto& app_ctx = *wifi_ctx->app_context;
    switch (cmd)
    {
        case WifiCommand::StartProvisioning: {
            if (app_ctx.ap_active)
            {
                app_ctx.ap_cancel = true;
                printf("[wifi] ap stop requested\n");
                break;
            }

            printf("[wifi] Button requested ap provisioning\n");
            app_ctx.set_network_led_state(NetworkLedState::Provisioning);
            app_ctx.ap_cancel = false;
            app_ctx.ap_active = true;

            wifi_ctx->mqtt_client->set_wifi_ready(false);

            const auto reboot =
                wifi_ctx->provisioner->start_ap_and_serve(config::ap::kSessionTimeoutMs,
                                                          *wifi_ctx->mqtt_client->get_sensor_controller(),
                                                          (bool*)&app_ctx.ap_cancel);

            app_ctx.ap_active = false;

            if (reboot)
            {
                printf("[wifi] Configuration updated, rebooting...\n");
                watchdog_reboot(0, 0, 0);
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
            else
            {
                SystemConfig config;
                if (FlashManager::load_config(config) and config.wifi.valid)
                {
                    connected = wifi_ctx->provisioner->connect_sta(config.wifi);
                    wifi_ctx->mqtt_client->set_wifi_ready(connected);
                    if (config.mqtt.enabled)
                    {
                        (void)wifi_ctx->mqtt_client->init(config.mqtt);
                    }
                }
                else
                {
                    connected = connected and wifi_ctx->provisioner->is_connected();
                    wifi_ctx->mqtt_client->set_wifi_ready(connected);
                }
            }

            app_ctx.set_network_led_state(connected ? NetworkLedState::Connected : NetworkLedState::Off);
            break;
        }
        case WifiCommand::Reboot: {
            printf("[wifi] Reboot requested, blinking error LED 3x\n");
            blink_error_async(3, pdMS_TO_TICKS(200), pdMS_TO_TICKS(200));
            watchdog_reboot(0, 0, 0);
            vTaskDelay(pdMS_TO_TICKS(100));
            break;
        }
    }
}

void handle_initial_connection(WifiTaskContext* const wifi_ctx, const SystemConfig& config, bool& connected)
{
    const auto connected_status = wifi_ctx->provisioner->connect_sta(config.wifi);
    if (connected_status)
    {
        wifi_ctx->mqtt_client->set_wifi_ready(true);
        if (config.mqtt.enabled)
        {
            (void)wifi_ctx->mqtt_client->init(config.mqtt);
        }
        wifi_ctx->app_context->set_network_led_state(NetworkLedState::Connected);
        wifi_ctx->app_context->set_wifi_error(false);
    }
    else
    {
        wifi_ctx->mqtt_client->set_wifi_ready(false);
        wifi_ctx->app_context->set_network_led_state(NetworkLedState::Off);
        printf("[wifi] No valid connection.\n");
        wifi_ctx->app_context->set_wifi_error(true);
    }
    connected = connected_status;
}

void handle_connection_retry(WifiTaskContext* const wifi_ctx,
                             const SystemConfig&    config,
                             bool&                  connected,
                             uint32_t&              last_connection_attempt)
{
    const auto         now                          = utils::get_time_since_boot();
    constexpr uint32_t connection_retry_interval_ms = 15'000;

    if (now - last_connection_attempt < connection_retry_interval_ms)
    {
        return;
    }

    printf("[wifi] Retrying connection...\n");
    wifi_ctx->app_context->set_network_led_state(NetworkLedState::Connecting);
    connected               = wifi_ctx->provisioner->connect_sta(config.wifi);
    last_connection_attempt = utils::get_time_since_boot();

    if (connected)
    {
        wifi_ctx->mqtt_client->set_wifi_ready(true);
        if (config.mqtt.enabled)
        {
            (void)wifi_ctx->mqtt_client->init(config.mqtt);
        }
        wifi_ctx->app_context->set_network_led_state(NetworkLedState::Connected);
        wifi_ctx->app_context->set_wifi_error(false);
    }
    else
    {
        wifi_ctx->app_context->set_network_led_state(NetworkLedState::Off);
        wifi_ctx->app_context->set_wifi_error(true);
    }
}

}  // namespace

void wifi_provision_task(void* const params)
{
    auto* wifi_ctx = static_cast<WifiTaskContext*>(params);
    if ((wifi_ctx == nullptr) or (wifi_ctx->provisioner == nullptr) or (wifi_ctx->mqtt_client == nullptr)) [[unlikely]]
    {
        vTaskDelete(nullptr);
    }

    wifi_ctx->app_context->set_network_led_state(NetworkLedState::Connecting);

    SystemConfig config;
    if (not FlashManager::load_config(config))
    {
        config = {};
    }

    bool connected = false;
    handle_initial_connection(wifi_ctx, config, connected);

    wifi_ctx->app_context->ap_active = false;

    uint32_t last_connection_attempt = utils::get_time_since_boot();

    while (true)
    {
        WifiCommand cmd{};
        auto* const queue = wifi_ctx->app_context->wifi_command_queue;
        if ((queue != nullptr) and (xQueueReceive(queue, &cmd, pdMS_TO_TICKS(100)) == pdPASS))
        {
            process_wifi_command(cmd, wifi_ctx, connected);
        }

        if (not connected and not wifi_ctx->app_context->ap_active and config.wifi.valid)
        {
            handle_connection_retry(wifi_ctx, config, connected, last_connection_attempt);
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
