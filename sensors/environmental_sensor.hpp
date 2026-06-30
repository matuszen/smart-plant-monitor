#pragma once

#include <hardware/i2c.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "utils/types.hpp"

class EnvironmentalSensor final
{
public:
    struct CalibrationData
    {
        uint16_t dig_t1;
        int16_t  dig_t2;
        int16_t  dig_t3;

        uint16_t dig_p1;
        int16_t  dig_p2;
        int16_t  dig_p3;
        int16_t  dig_p4;
        int16_t  dig_p5;
        int16_t  dig_p6;
        int16_t  dig_p7;
        int16_t  dig_p8;
        int16_t  dig_p9;

        uint8_t dig_h1;
        int16_t dig_h2;
        uint8_t dig_h3;
        int16_t dig_h4;
        int16_t dig_h5;
        int8_t  dig_h6;
    };

    explicit EnvironmentalSensor(i2c_inst_t* i2c, uint8_t address = 0x76);
    ~EnvironmentalSensor() = default;

    EnvironmentalSensor(const EnvironmentalSensor&)            = delete;
    EnvironmentalSensor& operator=(const EnvironmentalSensor&) = delete;
    EnvironmentalSensor(EnvironmentalSensor&&)                 = delete;
    EnvironmentalSensor& operator=(EnvironmentalSensor&&)      = delete;

    bool                           init();
    std::optional<EnvironmentData> read();
    bool                           is_available() const { return initialized_; }

private:
    i2c_inst_t*     i2c_         = nullptr;
    uint8_t         address_     = 0;
    bool            initialized_ = false;
    CalibrationData calib_       = {};
    int32_t         t_fine_      = 0;

    bool write_reg(uint8_t reg, uint8_t value);
    bool read_regs(uint8_t reg, uint8_t* buf, size_t len);
    bool read_calibration_data();

    int32_t  compensate_temp(int32_t adc_t);
    int32_t  compensate_pressure(int32_t adc_p) const;
    uint32_t compensate_humidity(int32_t adc_h) const;
};
