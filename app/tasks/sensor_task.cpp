#include "app/tasks/sensor_task.hpp"

#include <FreeRTOS.h>
#include <pico/stdlib.h>
#include <pico/time.h>
#include <projdefs.h>
#include <task.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "app/context.hpp"
#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "config/config.hpp"
#include "network/mqtt_client.hpp"
#include "utils/common.hpp"
#include "utils/flash_manager.hpp"
#include "utils/types.hpp"

namespace
{

void log_environment(const SensorData& data)
{
    printf("  Environment: ");
    if (not data.environment.is_valid()) [[unlikely]]
    {
        printf("Unavailable\n");
        return;
    }
    printf("Temp=%.1f°C, Humidity=%.1f%%, Pressure=%.1fhPa\n",
           data.environment.temperature,
           data.environment.humidity,
           data.environment.pressure);
}

void log_light(const SensorData& data)
{
    printf("  Light: ");
    if (not data.light.is_valid()) [[unlikely]]
    {
        printf("Unavailable\n");
        return;
    }

    printf("%.1f lux", data.light.lux);
    if constexpr (config::kEnableSerialDebug)
    {
        printf(" (raw=%u)", data.light.raw_value);
    }
    printf("\n");
}

void log_soil(const SensorData& data)
{
    printf("  Soil Moisture: ");
    if (not data.soil.is_valid()) [[unlikely]]
    {
        printf("Error\n");
        return;
    }

    const auto* soil_status = "OK";
    if (data.soil.is_dry())
    {
        soil_status = "DRY";
    }
    else if (data.soil.is_wet())
    {
        soil_status = "WET";
    }

    printf("%.1f%%", data.soil.percentage);
    if constexpr (config::kEnableSerialDebug)
    {
        printf(" (raw=%u)", data.soil.raw_value);
    }
    printf(" - %s\n", soil_status);
}

void log_irrigation(const IrrigationController& irrigation_controller)
{
    printf("  Irrigation: %s (Mode: %d)\n",
           irrigation_controller.is_watering() ? "ACTIVE" : "Idle",
           static_cast<int>(irrigation_controller.get_mode()));
}

void log_water_level(const SensorData& data)
{
    printf("  Water Level: ");
    if (not data.water.is_valid()) [[unlikely]]
    {
        printf("Unavailable\n");
        return;
    }

    printf("%.0f%%\n", data.water.percentage);
}

void update_error_led_from_data(AppContext& ctx, const SensorData& data)
{
    const auto water_low = data.water.is_valid() and data.water.is_low();
    const auto sensors_bad =
        (not data.environment.is_valid()) or (not data.soil.is_valid()) or (not data.water.is_valid());
    ctx.set_sensor_error(water_low or sensors_bad);
}

SensorData handle_sensor_read(const uint32_t        now,
                              SensorController&     sensor_controller,
                              IrrigationController& irrigation_controller,
                              AppContext&           ctx,
                              const bool            force = false)
{
    printf("[%u] Reading sensors...\n", now);

    const auto data = sensor_controller.read_all_sensors();

    log_environment(data);
    log_light(data);
    log_soil(data);
    log_irrigation(irrigation_controller);
    log_water_level(data);
    update_error_led_from_data(ctx, data);

    irrigation_controller.update(data);

    const auto msg = AppMessage{
        .type         = AppMessage::MessageType::SensorData,
        .sensor_data  = data,
        .is_watering  = irrigation_controller.is_watering(),
        .force_update = force,
    };

    if (ctx.sensor_data_queue != nullptr)
    {
        xQueueSend(ctx.sensor_data_queue, &msg, 0);
    }

    return data;
}

void handle_water_level_error(const uint32_t        now,
                              uint32_t&             last_sensor_read,
                              bool&                 water_level_error,
                              SensorController&     sensor_controller,
                              IrrigationController& irrigation_controller,
                              AppContext&           ctx)
{
    const auto water_data = sensor_controller.read_water_level();
    if (water_data.is_valid() and not water_data.is_low())
    {
        water_level_error = false;
        const auto data   = handle_sensor_read(now, sensor_controller, irrigation_controller, ctx);
        water_level_error = (data.water.is_valid() and data.water.is_low());
    }
    else
    {
        SensorData dummy_data{};
        dummy_data.water = water_data;
        log_water_level(dummy_data);
        update_error_led_from_data(ctx, dummy_data);
    }
    last_sensor_read = now;
}

void handle_normal_sensor_read(const uint32_t        now,
                               uint32_t&             last_sensor_read,
                               bool&                 water_level_error,
                               SensorController&     sensor_controller,
                               IrrigationController& irrigation_controller,
                               AppContext&           ctx,
                               bool                  force = false)
{
    const auto data   = handle_sensor_read(now, sensor_controller, irrigation_controller, ctx, force);
    water_level_error = (data.water.is_valid() and data.water.is_low());
    last_sensor_read  = now;
}

bool should_perform_sensor_read(const uint32_t now,
                                const uint32_t last_sensor_read,
                                const uint32_t sensor_read_interval,
                                const bool     water_level_error)
{
    if (water_level_error)
    {
        constexpr uint32_t error_retry_interval_ms = 15'000;
        return (now - last_sensor_read >= error_retry_interval_ms);
    }
    return (now - last_sensor_read >= sensor_read_interval);
}

void handle_watering_state_change(bool&          was_watering,
                                  const bool     is_watering,
                                  const uint32_t now,
                                  uint32_t&      scheduled_read_time,
                                  bool&          pending_post_watering_read,
                                  AppContext&    ctx)
{
    if (was_watering and not is_watering)
    {
        AppMessage msg;
        msg.type = AppMessage::MessageType::ActivityLog;
        strncpy(msg.activity_text.data(), "Irrigation finished", msg.activity_text.size() - 1);
        msg.activity_text[msg.activity_text.size() - 1] = '\0';
        if (ctx.sensor_data_queue)
        {
            xQueueSend(ctx.sensor_data_queue, &msg, 0);
        }

        scheduled_read_time        = now + 60'000;
        pending_post_watering_read = true;
    }
    else if (not was_watering and is_watering)
    {
        AppMessage msg;
        msg.type = AppMessage::MessageType::ActivityLog;
        strncpy(msg.activity_text.data(), "Irrigation started", msg.activity_text.size() - 1);
        msg.activity_text[msg.activity_text.size() - 1] = '\0';
        if (ctx.sensor_data_queue)
        {
            xQueueSend(ctx.sensor_data_queue, &msg, 0);
        }
    }
    was_watering = is_watering;
}

void determine_sensor_read_needs(const uint32_t        now,
                                 const uint32_t        last_sensor_read,
                                 const uint32_t        sensor_read_interval,
                                 const bool            water_level_error,
                                 bool&                 should_read,
                                 bool&                 only_water_level,
                                 bool&                 force_update,
                                 const uint32_t        scheduled_read_time,
                                 bool&                 pending_post_watering_read,
                                 IrrigationController& irrigation_controller,
                                 MqttClient&           mqtt_client)
{
    if (mqtt_client.is_update_requested())
    {
        should_read  = true;
        force_update = true;
        mqtt_client.clear_update_request();
    }
    else
    {
        const bool is_manual_mode = (irrigation_controller.get_mode() == IrrigationMode::Manual);
        if (not is_manual_mode)
        {
            should_read = should_perform_sensor_read(now, last_sensor_read, sensor_read_interval, water_level_error);
            only_water_level = water_level_error and (now - last_sensor_read >= 15'000);
        }

        if (pending_post_watering_read and now >= scheduled_read_time)
        {
            should_read                = true;
            only_water_level           = false;
            pending_post_watering_read = false;
        }
    }
}

}  // namespace

void sensor_task(void* const params)
{
    auto& task_ctx              = *static_cast<SensorTaskContext*>(params);
    auto& app_ctx               = *task_ctx.app_context;
    auto& sensor_controller     = *task_ctx.sensor_controller;
    auto& irrigation_controller = *task_ctx.irrigation_controller;
    auto& mqtt_client           = *task_ctx.mqtt_client;

    SystemConfig config;
    if (not FlashManager::load_config(config)) [[unlikely]]
    {
        config = {};
    }

    auto sensor_read_interval = config.sensor_read_interval_ms;
    if (sensor_read_interval == 0)
    {
        sensor_read_interval = config::kDefaultSensorReadIntervalMs;
    }

    auto               last_sensor_read    = sensor_read_interval;
    constexpr uint32_t sensor_task_tick_ms = 100;

    bool     was_watering               = false;
    uint32_t scheduled_read_time        = 0;
    bool     pending_post_watering_read = false;
    bool     water_level_error          = false;

    while (true)
    {
        const auto now         = utils::get_time_since_boot();
        const auto is_watering = irrigation_controller.is_watering();
        app_ctx.set_activity_led_state(is_watering);

        handle_watering_state_change(was_watering,
                                     is_watering,
                                     now,
                                     scheduled_read_time,
                                     pending_post_watering_read,
                                     app_ctx);

        bool should_read      = false;
        bool only_water_level = false;
        bool force_update     = false;

        determine_sensor_read_needs(now,
                                    last_sensor_read,
                                    sensor_read_interval,
                                    water_level_error,
                                    should_read,
                                    only_water_level,
                                    force_update,
                                    scheduled_read_time,
                                    pending_post_watering_read,
                                    irrigation_controller,
                                    mqtt_client);

        if (should_read)
        {
            app_ctx.set_activity_led_state(true);

            if (only_water_level)
            {
                handle_water_level_error(now,
                                         last_sensor_read,
                                         water_level_error,
                                         sensor_controller,
                                         irrigation_controller,
                                         app_ctx);
            }
            else
            {
                handle_normal_sensor_read(now,
                                          last_sensor_read,
                                          water_level_error,
                                          sensor_controller,
                                          irrigation_controller,
                                          app_ctx,
                                          force_update);
            }

            app_ctx.set_activity_led_state(irrigation_controller.is_watering());
        }

        vTaskDelay(pdMS_TO_TICKS(sensor_task_tick_ms));
    }
}
