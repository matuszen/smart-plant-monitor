#include "app/tasks/task_entry.hpp"

#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <hardware/watchdog.h>
#include <pico/time.h>
#include <projdefs.h>
#include <task.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "app/context.hpp"
#include "app/controllers/connection_controller.hpp"
#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "app/tasks/button_task.hpp"
#include "app/tasks/led_task.hpp"
#include "app/tasks/network_task.hpp"
#include "app/tasks/sensor_task.hpp"
#include "app/tasks/task_config.hpp"
#include "app/tasks/wifi_task.hpp"
#include "config/config.hpp"
#include "network/mqtt_client.hpp"

namespace
{

void init_user_interface_pins()
{
    gpio_init(config::kLedStatusPin);
    gpio_init(config::kLedNetworkPin);
    gpio_init(config::kLedErrorPin);

    gpio_set_dir(config::kLedStatusPin, GPIO_OUT);
    gpio_set_dir(config::kLedNetworkPin, GPIO_OUT);
    gpio_set_dir(config::kLedErrorPin, GPIO_OUT);

    gpio_put(config::kLedStatusPin, false);
    gpio_put(config::kLedNetworkPin, false);
    gpio_put(config::kLedErrorPin, false);

    gpio_init(config::kButtonPin);
    gpio_set_dir(config::kButtonPin, GPIO_IN);
    gpio_pull_down(config::kButtonPin);
}

void blink_error_blocking(const uint8_t times, const uint32_t on_ms = 150, const uint32_t off_ms = 150)
{
    for (uint8_t i = 0; i < times; ++i)
    {
        gpio_put(config::kLedErrorPin, true);
        sleep_ms(on_ms);
        gpio_put(config::kLedErrorPin, false);
        sleep_ms(off_ms);
    }
}

void irrigation_task(void* const params)
{
    auto& irrigation_controller = *static_cast<IrrigationController*>(params);
    while (true)
    {
        watchdog_update();
        irrigation_controller.check_watering_timeout();

        const auto sleep_ms_value = irrigation_controller.next_sleep_hint_ms();
        const auto actual_sleep   = std::min(sleep_ms_value, static_cast<uint32_t>(2'000));

        vTaskDelay(pdMS_TO_TICKS(actual_sleep));
    }
}

}  // namespace

void start_app_tasks(IrrigationController& irrigation_controller,
                     MqttClient&           mqtt_client,
                     ConnectionController& connection_controller)
{
    init_user_interface_pins();

    blink_error_blocking(3);

    static auto app_context = AppContext{
        .wifi_command_queue = xQueueCreate(2, sizeof(WifiCommand)),
        .sensor_data_queue  = xQueueCreate(5, sizeof(AppMessage)),
        .led_state_mutex    = xSemaphoreCreateMutex(),
        .led_state          = LedSharedState{},
    };

    if ((app_context.led_state_mutex == nullptr) or (app_context.wifi_command_queue == nullptr) or
        (app_context.sensor_data_queue == nullptr)) [[unlikely]]
    {
        printf("[AppTasks] Failed to create synchronization primitives\n");
    }

    static auto wifi_ctx = WifiTaskContext{
        .provisioner = &connection_controller,
        .mqtt_client = &mqtt_client,
        .app_context = &app_context,
    };

    static auto network_ctx = NetworkTaskContext{
        .mqtt_client = &mqtt_client,
        .app_context = &app_context,
    };

    static auto sensor_ctx = SensorTaskContext{
        .sensor_controller     = mqtt_client.get_sensor_controller(),
        .irrigation_controller = &irrigation_controller,
        .app_context           = &app_context,
        .mqtt_client           = &mqtt_client,
    };

    xTaskCreate(wifi_provision_task, "wifi_prov", kWifiProvStack, &wifi_ctx, kWifiProvPriority, nullptr);

    xTaskCreate(button_task, "button", kButtonTaskStack, &app_context, kButtonTaskPriority, nullptr);
    xTaskCreate(led_task, "leds", kLedTaskStack, &app_context, kLedTaskPriority, nullptr);

    xTaskCreate(sensor_task, "sensor_task", kSensorTaskStack, &sensor_ctx, kSensorTaskPriority, nullptr);
    xTaskCreate(network_task, "network_task", kNetworkTaskStack, &network_ctx, kNetworkTaskPriority, nullptr);

    xTaskCreate(irrigation_task,
                "irrigation_task",
                kIrrigationTaskStack,
                &irrigation_controller,
                kIrrigationTaskPriority,
                nullptr);

    printf("[AppTasks] Starting FreeRTOS scheduler\n");
    vTaskStartScheduler();
}
