#include "app/controllers/sensor_controller.hpp"

#include <FreeRTOS.h>
#include <hardware/adc.h>
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/structs/io_bank0.h>
#include <pico/time.h>
#include <projdefs.h>
#include <semphr.h>

#include <cstdint>
#include <cstdio>
#include <memory>

#include "config/config.hpp"
#include "sensors/environmental_sensor.hpp"
#include "sensors/light_sensor.hpp"
#include "sensors/soil_moisture_sensor.hpp"
#include "sensors/water_level_sensor.hpp"
#include "utils/common.hpp"
#include "utils/types.hpp"

namespace
{

i2c_inst_t* resolve_i2c_instance(const uint8_t instance)
{
    switch (instance)
    {
        case 0:
            return i2c0;
        case 1:
            return i2c1;
        default:
            return nullptr;
    }
}

}  // namespace

bool SensorController::init()
{
    if (initialized_)
    {
        return true;
    }

    printf("[SensorController] Initializing...\n");

    sensor_mutex_ = xSemaphoreCreateRecursiveMutex();
    if (sensor_mutex_ == nullptr) [[unlikely]]
    {
        printf("[SensorController] ERROR: Failed to create sensor mutex\n");
        return false;
    }

    adc_init();

    auto* shared_i2c = resolve_i2c_instance(config::kBme280I2cInstance);
    auto* water_i2c  = resolve_i2c_instance(config::kWaterLevelI2cInstance);

    if ((shared_i2c == nullptr) or (water_i2c == nullptr)) [[unlikely]]
    {
        printf("[SensorController] ERROR: Invalid I2C instance configuration\n");
        return false;
    }

    i2c_init(shared_i2c, config::kBme280I2cBaudrate);
    gpio_set_function(config::kBme280SdaPin, GPIO_FUNC_I2C);
    gpio_set_function(config::kBme280SclPin, GPIO_FUNC_I2C);
    gpio_pull_up(config::kBme280SdaPin);
    gpio_pull_up(config::kBme280SclPin);

    i2c_init(water_i2c, config::kWaterLevelI2cBaudrate);
    gpio_set_function(config::kWaterLevelSdaPin, GPIO_FUNC_I2C);
    gpio_set_function(config::kWaterLevelSclPin, GPIO_FUNC_I2C);
    gpio_pull_up(config::kWaterLevelSdaPin);
    gpio_pull_up(config::kWaterLevelSclPin);

    gpio_init(config::kWaterLevelPowerPin);
    gpio_set_dir(config::kWaterLevelPowerPin, GPIO_OUT);
    gpio_put(config::kWaterLevelPowerPin, true);

    environmental_sensor_ = std::make_unique<EnvironmentalSensor>(shared_i2c, config::kBme280I2cAddress);
    if (not environmental_sensor_->init()) [[unlikely]]
    {
        printf("[SensorController] WARNING: BME280 not detected\n");
        environmental_sensor_.reset();
    }
    light_sensor_ = std::make_unique<LightSensor>(shared_i2c, config::kLightSensorI2cAddress);
    if (not light_sensor_->init()) [[unlikely]]
    {
        printf("[SensorController] WARNING: BH1750 not detected\n");
        light_sensor_.reset();
    }

    soil_sensor_ = std::make_unique<SoilMoistureSensor>(config::kSoilMoistureAdcPin,
                                                        config::kSoilMoistureAdcChannel,
                                                        config::kSoilMoisturePowerUpPin);
    if (not soil_sensor_->init()) [[unlikely]]
    {
        printf("[SensorController] WARNING: Soil moisture sensor init failed\n");
        soil_sensor_.reset();
    }

    water_sensor_ =
        std::make_unique<WaterLevelSensor>(water_i2c, config::kWaterLevelLowAddr, config::kWaterLevelHighAddr);
    if (not water_sensor_->init()) [[unlikely]]
    {
        printf("[SensorController] WARNING: Water level sensor not detected\n");
        water_sensor_.reset();
    }

    initialized_ = true;
    printf("[SensorController] Initialization complete\n");
    return true;
}

SensorData SensorController::read_all_sensors() const
{
    return {
        .environment = read_bme280(),
        .light       = read_light_level(),
        .soil        = read_soil_moisture(),
        .water       = read_water_level(),
        .timestamp   = utils::get_time_since_boot(),
    };
}

EnvironmentData SensorController::read_bme280() const
{
    EnvironmentData result{};

    if (xSemaphoreTakeRecursive(sensor_mutex_, portMAX_DELAY) != pdPASS)
    {
        return result;
    }

    if (not environmental_sensor_)
    {
        xSemaphoreGiveRecursive(sensor_mutex_);
        return result;
    }

    const auto measurement = environmental_sensor_->read();
    if (measurement)
    {
        result = measurement.value();
    }

    xSemaphoreGiveRecursive(sensor_mutex_);
    return result;
}

LightLevelData SensorController::read_light_level() const
{
    LightLevelData result{};

    if (xSemaphoreTakeRecursive(sensor_mutex_, portMAX_DELAY) != pdPASS)
    {
        return result;
    }

    if (not light_sensor_)
    {
        xSemaphoreGiveRecursive(sensor_mutex_);
        return result;
    }
    const auto measurement = light_sensor_->read();
    if (measurement)
    {
        result = measurement.value();
    }

    xSemaphoreGiveRecursive(sensor_mutex_);
    return result;
}

SoilMoistureData SensorController::read_soil_moisture() const
{
    SoilMoistureData result{};

    if (xSemaphoreTakeRecursive(sensor_mutex_, portMAX_DELAY) != pdPASS)
    {
        return result;
    }

    if (not soil_sensor_)
    {
        xSemaphoreGiveRecursive(sensor_mutex_);
        return result;
    }

    const auto measurement = soil_sensor_->read();
    if (measurement)
    {
        result = measurement.value();
    }

    xSemaphoreGiveRecursive(sensor_mutex_);
    return result;
}

WaterLevelData SensorController::read_water_level() const
{
    WaterLevelData result{};

    if (xSemaphoreTakeRecursive(sensor_mutex_, portMAX_DELAY) != pdPASS)
    {
        return result;
    }

    if (not water_sensor_)
    {
        xSemaphoreGiveRecursive(sensor_mutex_);
        return result;
    }

    const auto measurement = water_sensor_->read();
    if (measurement)
    {
        result = measurement.value();
    }

    xSemaphoreGiveRecursive(sensor_mutex_);
    return result;
}

void SensorController::calibrate_soil_moisture(const uint16_t dry_value, const uint16_t wet_value)
{
    if (soil_sensor_)
    {
        soil_sensor_->calibrate(dry_value, wet_value);
    }
}

bool SensorController::is_initialized() const
{
    return initialized_;
}
