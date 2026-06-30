#pragma once

#include <hardware/i2c.h>

#include <cstdint>
#include <optional>

#include "config/config.hpp"
#include "utils/types.hpp"

class LightSensor final
{
public:
    explicit LightSensor(i2c_inst_t* i2c, uint8_t address = config::kLightSensorI2cAddress);
    ~LightSensor() = default;

    LightSensor(const LightSensor&)            = delete;
    LightSensor& operator=(const LightSensor&) = delete;
    LightSensor(LightSensor&&)                 = delete;
    LightSensor& operator=(LightSensor&&)      = delete;

    bool                          init();
    std::optional<LightLevelData> read();
    bool                          is_available() const { return initialized_; }

private:
    static constexpr uint8_t kPowerOnCmd         = 0x01;
    static constexpr uint8_t kResetCmd           = 0x07;
    static constexpr uint8_t kContHighResModeCmd = 0x10;

    i2c_inst_t* i2c_                = nullptr;
    uint8_t     address_            = 0;
    bool        initialized_        = false;
    bool        read_failed_logged_ = false;

    bool write_command(uint8_t command);
};
