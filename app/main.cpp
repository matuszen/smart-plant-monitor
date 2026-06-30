#include <FreeRTOS.h>
#include <hardware/gpio.h>
#include <hardware/watchdog.h>
#include <pico/platform/common.h>
#include <pico/platform/panic.h>
#include <pico/stdio.h>
#include <pico/stdlib.h>
#include <pico/time.h>
#include <task.h>

#include <cstdint>
#include <cstdio>

#include "app/controllers/connection_controller.hpp"
#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "app/tasks/task_entry.hpp"
#include "config/config.hpp"
#include "network/mqtt_client.hpp"
#include "utils/flash_manager.hpp"
#include "utils/types.hpp"

namespace
{

SensorController& sensor_controller()
{
    static SensorController instance;
    return instance;
}

IrrigationController& irrigation_controller()
{
    static IrrigationController instance(sensor_controller());
    return instance;
}

MqttClient& mqtt_client()
{
    static MqttClient instance(sensor_controller(), irrigation_controller());
    return instance;
}

ConnectionController& connection_controller()
{
    static ConnectionController instance;
    return instance;
}

void init_system()
{
    printf("\n");
    printf("=================================================\n");
    printf("  %.*s v%.*s\n",
           config::system::kName.size(),
           config::system::kName.data(),
           config::system::kVersion.size(),
           config::system::kVersion.data());
    printf("=================================================\n\n");

    if (not sensor_controller().init()) [[unlikely]]
    {
        printf("ERROR: SensorController initialization failed!\n");
    }

    if (not irrigation_controller().init()) [[unlikely]]
    {
        printf("ERROR: IrrigationController initialization failed!\n");
    }

    SystemConfig config;
    if (FlashManager::load_config(config)) [[likely]]
    {
        irrigation_controller().set_mode(config.irrigation_mode);
        printf("Configuration loaded. Irrigation Mode: %d\n", static_cast<int32_t>(config.irrigation_mode));
    }

    printf("\n=================================================\n");
    printf("System Configuration:\n");
    printf("- Environmental Sensor (BME280): GP%d (SDA), GP%d (SCL)\n", config::kBme280SdaPin, config::kBme280SclPin);
    printf("- Light (BH1750) on I2C%u: GP%d (SDA), GP%d (SCL) addr 0x%02X\n",
           config::kLightSensorI2cInstance,
           config::kLightSensorSdaPin,
           config::kLightSensorSclPin,
           config::kLightSensorI2cAddress);
    printf("- Soil Moisture: GP%d (ADC%d)\n", config::kSoilMoistureAdcPin, config::kSoilMoistureAdcChannel);
    printf("- Water Level: Grove sensor on I2C%u (addr 0x%02X/0x%02X)\n",
           config::kWaterLevelI2cInstance,
           config::kWaterLevelLowAddr,
           config::kWaterLevelHighAddr);
    printf("- Pump control: GP%d\n", config::kPumpControlPin);
    printf("=================================================\n\n");

    printf("System ready! Starting tasks...\n\n");
}

}  // namespace

int main(const int /*argc*/, const char* const /*argv*/[])
{
    stdio_init_all();
    watchdog_enable(config::kWatchdogDelayMs, true);

    if constexpr (config::kEnableSerialDebug)
    {
        sleep_ms(config::kInitialDelayMs);
    }

    init_system();
    start_app_tasks(irrigation_controller(), mqtt_client(), connection_controller());

    while (true)
    {
        tight_loop_contents();
    }

    return 0;
}
