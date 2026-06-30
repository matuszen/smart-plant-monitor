#pragma once

#include <hardware/adc.h>
#include <hardware/gpio.h>

#include <cstdint>
#include <optional>

#include "config/config.hpp"
#include "utils/types.hpp"

class SoilMoistureSensor final
{
public:
    explicit SoilMoistureSensor(uint8_t adc_pin     = config::kSoilMoistureAdcPin,
                                uint8_t adc_channel = config::kSoilMoistureAdcChannel,
                                uint8_t power_pin   = config::kSoilMoisturePowerUpPin);
    ~SoilMoistureSensor() = default;

    SoilMoistureSensor(const SoilMoistureSensor&)            = delete;
    SoilMoistureSensor& operator=(const SoilMoistureSensor&) = delete;
    SoilMoistureSensor(SoilMoistureSensor&&)                 = delete;
    SoilMoistureSensor& operator=(SoilMoistureSensor&&)      = delete;

    bool                            init();
    std::optional<SoilMoistureData> read();
    bool                            is_available() const { return initialized_; }

    void calibrate(uint16_t dry_value, uint16_t wet_value);

private:
    uint8_t adc_pin_     = 0;
    uint8_t adc_channel_ = 0;
    uint8_t power_pin_   = 0;
    bool    initialized_ = false;

    uint16_t soil_dry_value_ = config::kSoilDryValue;
    uint16_t soil_wet_value_ = config::kSoilWetValue;

    static uint16_t read_adc(uint8_t channel);
    static float    map_to_percentage(uint16_t value, uint16_t min_val, uint16_t max_val);
};
