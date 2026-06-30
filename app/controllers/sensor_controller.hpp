#pragma once

#include <FreeRTOS.h>
#include <hardware/i2c.h>
#include <semphr.h>

#include <cstdint>
#include <memory>

#include "sensors/environmental_sensor.hpp"
#include "sensors/light_sensor.hpp"
#include "sensors/soil_moisture_sensor.hpp"
#include "sensors/water_level_sensor.hpp"
#include "utils/types.hpp"

class SensorController final
{
public:
    SensorController()  = default;
    ~SensorController() = default;

    SensorController(const SensorController&)            = delete;
    SensorController& operator=(const SensorController&) = delete;
    SensorController(SensorController&&)                 = delete;
    SensorController& operator=(SensorController&&)      = delete;

    bool init();

    SensorData read_all_sensors() const;

    EnvironmentData  read_bme280() const;
    LightLevelData   read_light_level() const;
    SoilMoistureData read_soil_moisture() const;
    WaterLevelData   read_water_level() const;

    void calibrate_soil_moisture(uint16_t dry_value, uint16_t wet_value);

    bool is_initialized() const;

private:
    bool                      initialized_  = false;
    mutable SemaphoreHandle_t sensor_mutex_ = nullptr;

    std::unique_ptr<EnvironmentalSensor> environmental_sensor_;
    std::unique_ptr<LightSensor>         light_sensor_;
    std::unique_ptr<WaterLevelSensor>    water_sensor_;
    std::unique_ptr<SoilMoistureSensor>  soil_sensor_;
};
