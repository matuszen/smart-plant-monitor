#include "sensors/environmental_sensor.hpp"

#include <hardware/i2c.h>
#include <pico/time.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "utils/types.hpp"

namespace
{

inline constexpr uint8_t kRegId       = 0xD0;
inline constexpr uint8_t kRegReset    = 0xE0;
inline constexpr uint8_t kRegCtrlHum  = 0xF2;
inline constexpr uint8_t kRegCtrlMeas = 0xF4;
inline constexpr uint8_t kRegConfig   = 0xF5;
inline constexpr uint8_t kRegPressMsb = 0xF7;
inline constexpr uint8_t kRegCalib00  = 0x88;
inline constexpr uint8_t kRegCalib26  = 0xE1;

inline constexpr uint8_t kChipId = 0x60;

}  // namespace

EnvironmentalSensor::EnvironmentalSensor(i2c_inst_t* i2c, const uint8_t address)
    : i2c_(i2c), address_(address)
{}

bool EnvironmentalSensor::init()
{
    if (initialized_) [[unlikely]]
    {
        return true;
    }

    if (i2c_ == nullptr) [[unlikely]]
    {
        printf("[BME280] ERROR: Missing I2C instance\n");
        return false;
    }

    uint8_t id = 0;
    if (not read_regs(kRegId, &id, 1) or id != kChipId) [[unlikely]]
    {
        printf("[BME280] Sensor not detected (ID=0x%02X)\n", id);
        return false;
    }

    write_reg(kRegReset, 0xB6);
    sleep_ms(100);

    if (not read_calibration_data()) [[unlikely]]
    {
        printf("[BME280] Failed to read calibration data\n");
        return false;
    }

    write_reg(kRegCtrlHum, 0x01);
    write_reg(kRegConfig, (0x05U << 5U) | (0x00U << 2U));
    write_reg(kRegCtrlMeas, (0x01U << 5U) | (0x01U << 2U) | 0x03U);

    initialized_ = true;
    printf("[BME280] Initialized (addr=0x%02X)\n", address_);
    return true;
}

std::optional<EnvironmentData> EnvironmentalSensor::read()
{
    if (not initialized_ and not init()) [[unlikely]]
    {
        return std::nullopt;
    }

    std::array<uint8_t, 8> data{};
    if (not read_regs(kRegPressMsb, data.data(), data.size())) [[unlikely]]
    {
        printf("[BME280] Read failed\n");
        initialized_ = false;
        return std::nullopt;
    }

    const auto adc_p = static_cast<int32_t>((data[0] << 12) | (data[1] << 4) | (data[2] >> 4));
    const auto adc_t = static_cast<int32_t>((data[3] << 12) | (data[4] << 4) | (data[5] >> 4));
    const auto adc_h = static_cast<int32_t>((data[6] << 8) | data[7]);

    const auto temp  = compensate_temp(adc_t);
    const auto press = compensate_pressure(adc_p);
    const auto hum   = compensate_humidity(adc_h);

    const auto measurement = EnvironmentData{
        .temperature = static_cast<float>(temp) / 100.0F,
        .humidity    = static_cast<float>(hum) / 1'024.0F,
        .pressure    = static_cast<float>(press) / 25'600.0F,
        .valid       = true,
    };
    return measurement;
}

bool EnvironmentalSensor::write_reg(const uint8_t reg, const uint8_t value)
{
    const std::array<uint8_t, 2> data{reg, value};
    return i2c_write_blocking(i2c_, address_, data.data(), data.size(), false) == static_cast<int>(data.size());
}

bool EnvironmentalSensor::read_regs(const uint8_t reg, uint8_t* const buf, const size_t len)
{
    if (i2c_write_blocking(i2c_, address_, &reg, 1, true) != 1) [[unlikely]]
    {
        return false;
    }
    return i2c_read_blocking(i2c_, address_, buf, len, false) == static_cast<int>(len);
}

bool EnvironmentalSensor::read_calibration_data()
{
    std::array<uint8_t, 26> buf{};
    if (not read_regs(kRegCalib00, buf.data(), 24)) [[unlikely]]
    {
        return false;
    }

    calib_.dig_t1 = static_cast<uint16_t>((buf[1] << 8) | buf[0]);
    calib_.dig_t2 = static_cast<int16_t>((buf[3] << 8) | buf[2]);
    calib_.dig_t3 = static_cast<int16_t>((buf[5] << 8) | buf[4]);
    calib_.dig_p1 = static_cast<uint16_t>((buf[7] << 8) | buf[6]);
    calib_.dig_p2 = static_cast<int16_t>((buf[9] << 8) | buf[8]);
    calib_.dig_p3 = static_cast<int16_t>((buf[11] << 8) | buf[10]);
    calib_.dig_p4 = static_cast<int16_t>((buf[13] << 8) | buf[12]);
    calib_.dig_p5 = static_cast<int16_t>((buf[15] << 8) | buf[14]);
    calib_.dig_p6 = static_cast<int16_t>((buf[17] << 8) | buf[16]);
    calib_.dig_p7 = static_cast<int16_t>((buf[19] << 8) | buf[18]);
    calib_.dig_p8 = static_cast<int16_t>((buf[21] << 8) | buf[20]);
    calib_.dig_p9 = static_cast<int16_t>((buf[23] << 8) | buf[22]);

    uint8_t h1 = 0;
    if (not read_regs(0xA1, &h1, 1)) [[unlikely]]
    {
        return false;
    }
    calib_.dig_h1 = h1;

    if (not read_regs(kRegCalib26, buf.data(), 7)) [[unlikely]]
    {
        return false;
    }

    calib_.dig_h2 = static_cast<int16_t>((buf[1] << 8) | buf[0]);
    calib_.dig_h3 = buf[2];
    calib_.dig_h4 = static_cast<int16_t>((buf[3] << 4) | (buf[4] & 0x0F));
    calib_.dig_h5 = static_cast<int16_t>((buf[5] << 4) | (buf[4] >> 4));
    calib_.dig_h6 = static_cast<int8_t>(buf[6]);
    return true;
}

int32_t EnvironmentalSensor::compensate_temp(const int32_t adc_t)
{
    const auto var1 =
        ((((adc_t >> 3) - (static_cast<int32_t>(calib_.dig_t1) << 1))) * static_cast<int32_t>(calib_.dig_t2)) >> 11;
    const auto var2 = (((((adc_t >> 4) - static_cast<int32_t>(calib_.dig_t1)) *
                         ((adc_t >> 4) - static_cast<int32_t>(calib_.dig_t1))) >>
                        12) *
                       static_cast<int32_t>(calib_.dig_t3)) >>
                      14;
    t_fine_ = var1 + var2;
    return (t_fine_ * 5 + 128) >> 8;
}

int32_t EnvironmentalSensor::compensate_pressure(const int32_t adc_p) const
{
    auto var1 = static_cast<int64_t>(t_fine_) - 128'000;
    auto var2 = var1 * var1 * static_cast<int64_t>(calib_.dig_p6);

    var2 = var2 + ((var1 * static_cast<int64_t>(calib_.dig_p5)) << 17);
    var2 = var2 + (static_cast<int64_t>(calib_.dig_p4) << 35);
    var1 = ((var1 * var1 * static_cast<int64_t>(calib_.dig_p3)) >> 8) +
           ((var1 * static_cast<int64_t>(calib_.dig_p2)) << 12);
    var1 = (((static_cast<int64_t>(1) << 47) + var1) * static_cast<int64_t>(calib_.dig_p1)) >> 33;

    if (var1 == 0)
    {
        return 0;
    }

    int64_t p = 1'048'576 - adc_p;
    p         = (((p << 31) - var2) * 3'125) / var1;
    var1      = (static_cast<int64_t>(calib_.dig_p9) * (p >> 13) * (p >> 13)) >> 25;
    var2      = (static_cast<int64_t>(calib_.dig_p8) * p) >> 19;
    p         = ((p + var1 + var2) >> 8) + (static_cast<int64_t>(calib_.dig_p7) << 4);

    return static_cast<int32_t>(p);
}

uint32_t EnvironmentalSensor::compensate_humidity(const int32_t adc_h) const
{
    auto v_x1_u32r = t_fine_ - 76'800;
    v_x1_u32r      = (((((adc_h << 14) - (static_cast<int32_t>(calib_.dig_h4) << 20) -
                    (static_cast<int32_t>(calib_.dig_h5) * v_x1_u32r)) +
                   16'384) >>
                  15) *
                 (((((((v_x1_u32r * static_cast<int32_t>(calib_.dig_h6)) >> 10) *
                      (((v_x1_u32r * static_cast<int32_t>(calib_.dig_h3)) >> 11) + 32'768)) >>
                     10) +
                    2'097'152) *
                       static_cast<int32_t>(calib_.dig_h2) +
                   8'192) >>
                  14));
    v_x1_u32r =
        v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) * static_cast<int32_t>(calib_.dig_h1)) >> 4);
    v_x1_u32r = (v_x1_u32r < 0) ? 0 : v_x1_u32r;
    v_x1_u32r = (v_x1_u32r > 419'430'400) ? 419'430'400 : v_x1_u32r;
    return static_cast<uint32_t>(v_x1_u32r >> 12);
}
