#include "sensors/soil_moisture_sensor.hpp"

#include <hardware/adc.h>
#include <hardware/gpio.h>
#include <pico/time.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "config/config.hpp"
#include "utils/types.hpp"

SoilMoistureSensor::SoilMoistureSensor(const uint8_t adc_pin, const uint8_t adc_channel, const uint8_t power_pin)
    : adc_pin_(adc_pin), adc_channel_(adc_channel), power_pin_(power_pin)
{}

bool SoilMoistureSensor::init()
{
    if (initialized_)
    {
        return true;
    }

    adc_init();
    adc_gpio_init(adc_pin_);

    gpio_init(power_pin_);
    gpio_set_dir(power_pin_, GPIO_OUT);
    gpio_put(power_pin_, false);

    initialized_ = true;
    return initialized_;
}

std::optional<SoilMoistureData> SoilMoistureSensor::read()
{
    if (not initialized_ and not init()) [[unlikely]]
    {
        return std::nullopt;
    }

    SoilMoistureData data{};

    gpio_put(power_pin_, true);
    sleep_ms(config::kSoilMoisturePowerUpMs);
    data.raw_value = read_adc(adc_channel_);
    gpio_put(power_pin_, false);

    data.percentage = 100.0F - map_to_percentage(data.raw_value, soil_wet_value_, soil_dry_value_);
    data.percentage = std::clamp(data.percentage, 0.0F, 100.0F);
    data.valid      = true;

    return data;
}

void SoilMoistureSensor::calibrate(const uint16_t dry_value, const uint16_t wet_value)
{
    soil_dry_value_ = dry_value;
    soil_wet_value_ = wet_value;
    printf("[SoilMoistureSensor] Calibrated: dry=%u, wet=%u\n", dry_value, wet_value);
}

uint16_t SoilMoistureSensor::read_adc(const uint8_t channel)
{
    adc_select_input(channel);
    return adc_read();
}

float SoilMoistureSensor::map_to_percentage(const uint16_t value, const uint16_t min_val, const uint16_t max_val)
{
    if (max_val <= min_val)
    {
        return 0.0F;
    }
    if (value <= min_val)
    {
        return 0.0F;
    }
    if (value >= max_val)
    {
        return 100.0F;
    }
    return (static_cast<float>(value - min_val) / static_cast<float>(max_val - min_val)) * 100.0F;
}
