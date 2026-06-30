#include "app/tasks/network_task.hpp"

#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <pico/stdlib.h>
#include <projdefs.h>
#include <task.h>

#include <cstdint>
#include <cstring>

#include "app/context.hpp"
#include "network/mqtt_client.hpp"
#include "utils/common.hpp"

namespace
{

void update_network_led_state(MqttClient& mqtt, AppContext& ctx)
{
    if (mqtt.is_connected())
    {
        ctx.set_network_led_state(NetworkLedState::MqttConnected);
    }
    else
    {
        const auto current_led = ctx.read_led_state().network;
        if (current_led == NetworkLedState::MqttConnected)
        {
            ctx.set_network_led_state(NetworkLedState::Connected);
        }
    }
}

}  // namespace

void network_task(void* const params)
{
    auto* ctx_struct = static_cast<NetworkTaskContext*>(params);
    auto* mqtt       = ctx_struct->mqtt_client;
    auto* app_ctx    = ctx_struct->app_context;

    constexpr uint32_t task_tick_ms = 50;

    while (true)
    {
        const auto now = utils::get_time_since_boot();
        mqtt->loop(now);

        update_network_led_state(*mqtt, *app_ctx);

        AppMessage msg{};
        if (app_ctx->sensor_data_queue != nullptr)
        {
            while (xQueueReceive(app_ctx->sensor_data_queue, &msg, 0) == pdPASS)
            {
                if (msg.type == AppMessage::MessageType::SensorData)
                {
                    mqtt->publish_sensor_state(now, msg.sensor_data, msg.is_watering, msg.force_update);
                }
                else if (msg.type == AppMessage::MessageType::ActivityLog)
                {
                    mqtt->publish_activity(msg.activity_text.data());
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(task_tick_ms));
    }
}
