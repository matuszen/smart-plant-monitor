#pragma once

#include <hardware/i2c.h>

#include <cstdint>
#include <optional>

#include "config/config.hpp"
#include "utils/types.hpp"

class WaterLevelSensor final
{
public:
    explicit WaterLevelSensor(i2c_inst_t* i2c,
                              uint8_t     low_address  = config::kWaterLevelLowAddr,
                              uint8_t     high_address = config::kWaterLevelHighAddr);
    ~WaterLevelSensor() = default;

    WaterLevelSensor(const WaterLevelSensor&)            = delete;
    WaterLevelSensor& operator=(const WaterLevelSensor&) = delete;
    WaterLevelSensor(WaterLevelSensor&&)                 = delete;
    WaterLevelSensor& operator=(WaterLevelSensor&&)      = delete;

    bool                          init();
    std::optional<WaterLevelData> read();
    bool                          is_available() const { return initialized_; }

private:
    static constexpr uint8_t kLowSections   = 8;
    static constexpr uint8_t kHighSections  = 12;
    static constexpr uint8_t kTotalSections = kLowSections + kHighSections;
    static_assert(kTotalSections == config::kWaterLevelTotalSections, "Water level section count mismatch");

    i2c_inst_t* i2c_          = nullptr;
    uint8_t     low_address_  = 0;
    uint8_t     high_address_ = 0;
    bool        initialized_  = false;
};
