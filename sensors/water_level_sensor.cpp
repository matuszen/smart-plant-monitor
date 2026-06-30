#include "sensors/water_level_sensor.hpp"

#include <hardware/i2c.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "config/config.hpp"
#include "utils/types.hpp"

WaterLevelSensor::WaterLevelSensor(i2c_inst_t* i2c, const uint8_t low_address, const uint8_t high_address)
    : i2c_(i2c), low_address_(low_address), high_address_(high_address)
{}

bool WaterLevelSensor::init()
{
    if (initialized_)
    {
        return true;
    }
    if (i2c_ == nullptr) [[unlikely]]
    {
        printf("[WaterLevelSensor] ERROR: Missing I2C instance\n");
        return false;
    }
    initialized_ = true;
    return true;
}

std::optional<WaterLevelData> WaterLevelSensor::read()
{
    if (not initialized_ and not init()) [[unlikely]]
    {
        return std::nullopt;
    }

    std::array<uint8_t, kTotalSections> sensor_data{};

    const auto ret_low  = i2c_read_blocking(i2c_, low_address_, sensor_data.data(), kLowSections, false);
    const auto ret_high = i2c_read_blocking(i2c_, high_address_, &sensor_data[kLowSections], kHighSections, false);

    if ((ret_low < 0) and (ret_high < 0)) [[unlikely]]
    {
        printf("[WaterLevelSensor] I2C error: sensor did not respond\n");
        return std::nullopt;
    }

    const auto active_sections = static_cast<float>(std::ranges::count_if(sensor_data, [](const uint8_t v) -> bool {
        return v > config::kWaterLevelTouchThreshold;
    }));

    const auto water_level_reading = WaterLevelData{
        .percentage      = std::min(100.0F, (active_sections / kTotalSections) * 100.0F),
        .active_sections = static_cast<uint16_t>(active_sections * config::kWaterLevelSectionHeightMm),
        .valid           = true,
    };
    return water_level_reading;
}
