#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <hardware/structs/io_bank0.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include <array>
#include <cstdint>
#include <cstdio>

namespace
{

inline constexpr uint8_t kBme280Addr = 0x76;

inline constexpr uint32_t kI2cBaud   = 400'000;
inline constexpr uint8_t  kI2cSdaPin = 4;
inline constexpr uint8_t  kI2cSclPin = 5;

inline constexpr uint8_t kRegId       = 0xD0;
inline constexpr uint8_t kRegReset    = 0xE0;
inline constexpr uint8_t kRegCtrlHum  = 0xF2;
inline constexpr uint8_t kRegCtrlMeas = 0xF4;
inline constexpr uint8_t kRegConfig   = 0xF5;
inline constexpr uint8_t kRegPressMsb = 0xF7;
inline constexpr uint8_t kRegCalib00  = 0x88;
inline constexpr uint8_t kRegCalib26  = 0xE1;

struct CalibData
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

int32_t get_t_fine()
{
    static int32_t t_fine{};
    return t_fine;
}

CalibData& get_calib_data()
{
    static CalibData calib{};
    return calib;
}

void setup_hardware()
{
    stdio_init_all();

    i2c_init(i2c0, kI2cBaud);
    gpio_set_function(kI2cSdaPin, GPIO_FUNC_I2C);
    gpio_set_function(kI2cSclPin, GPIO_FUNC_I2C);

    gpio_pull_up(kI2cSdaPin);
    gpio_pull_up(kI2cSclPin);
}

void write_reg(uint8_t reg, uint8_t value)
{
    const std::array<uint8_t, 2> data{reg, value};
    i2c_write_blocking(i2c0, kBme280Addr, data.data(), 2, false);
}

void read_regs(uint8_t reg, uint8_t* buf, size_t len)
{
    i2c_write_blocking(i2c0, kBme280Addr, &reg, 1, true);
    i2c_read_blocking(i2c0, kBme280Addr, buf, len, false);
}

bool bme280_init()
{
    uint8_t id{};
    read_regs(kRegId, &id, 1);
    if (id != 0x60)
    {
        printf("Error: BME280 not detected! Read ID: 0x%02X\n", id);
        return false;
    }
    printf("BME280 founded. ID: 0x%02X\n", id);

    write_reg(kRegReset, 0xB6);
    sleep_ms(100);

    auto calib = get_calib_data();

    std::array<uint8_t, 26> buf{};
    read_regs(kRegCalib00, buf.data(), 24);
    calib.dig_t1 = (uint16_t)((buf[1] << 8) | buf[0]);
    calib.dig_t2 = (int16_t)((buf[3] << 8) | buf[2]);
    calib.dig_t3 = (int16_t)((buf[5] << 8) | buf[4]);
    calib.dig_p1 = (uint16_t)((buf[7] << 8) | buf[6]);
    calib.dig_p2 = (int16_t)((buf[9] << 8) | buf[8]);
    calib.dig_p3 = (int16_t)((buf[11] << 8) | buf[10]);
    calib.dig_p4 = (int16_t)((buf[13] << 8) | buf[12]);
    calib.dig_p5 = (int16_t)((buf[15] << 8) | buf[14]);
    calib.dig_p6 = (int16_t)((buf[17] << 8) | buf[16]);
    calib.dig_p7 = (int16_t)((buf[19] << 8) | buf[18]);
    calib.dig_p8 = (int16_t)((buf[21] << 8) | buf[20]);
    calib.dig_p9 = (int16_t)((buf[23] << 8) | buf[22]);

    read_regs(0xA1, &calib.dig_h1, 1);

    read_regs(kRegCalib26, buf.data(), 7);
    calib.dig_h2 = (int16_t)((buf[1] << 8) | buf[0]);
    calib.dig_h3 = (uint8_t)buf[2];
    calib.dig_h4 = (int16_t)((buf[3] << 4) | (buf[4] & 0x0F));
    calib.dig_h5 = (int16_t)((buf[5] << 4) | (buf[4] >> 4));
    calib.dig_h6 = (int8_t)buf[6];

    write_reg(kRegCtrlHum, 0x01);

    write_reg(kRegConfig, (0x05 << 5) | (0x00 << 2));

    write_reg(kRegCtrlMeas, (0x01 << 5) | (0x01 << 2) | 0x03);

    return true;
}

int32_t compensate_temp(int32_t adc_t)
{
    auto& calib  = get_calib_data();
    auto  t_fine = get_t_fine();

    int32_t var1{};
    int32_t var2{};
    var1 = ((((adc_t >> 3) - ((int32_t)calib.dig_t1 << 1))) * ((int32_t)calib.dig_t2)) >> 11;
    var2 = (((((adc_t >> 4) - ((int32_t)calib.dig_t1)) * ((adc_t >> 4) - ((int32_t)calib.dig_t1))) >> 12) *
            ((int32_t)calib.dig_t3)) >>
           14;
    t_fine = var1 + var2;
    return (t_fine * 5 + 128) >> 8;
}

uint32_t compensate_pressure(int32_t adc_p)
{
    auto& calib  = get_calib_data();
    auto  t_fine = get_t_fine();

    int64_t var1{};
    int64_t var2{};
    int64_t p{};
    var1 = ((int64_t)t_fine) - 128000;
    var2 = var1 * var1 * (int64_t)calib.dig_p6;
    var2 = var2 + ((var1 * (int64_t)calib.dig_p5) << 17);
    var2 = var2 + (((int64_t)calib.dig_p4) << 35);
    var1 = ((var1 * var1 * (int64_t)calib.dig_p3) >> 8) + ((var1 * (int64_t)calib.dig_p2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)calib.dig_p1) >> 33;

    if (var1 == 0)
    {
        return 0;
    }

    p    = 1048576 - adc_p;
    p    = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)calib.dig_p9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)calib.dig_p8) * p) >> 19;
    p    = ((p + var1 + var2) >> 8) + (((int64_t)calib.dig_p7) << 4);

    return static_cast<uint32_t>(p);
}

uint32_t compensate_humidity(int32_t adc_h)
{
    auto& calib  = get_calib_data();
    auto  t_fine = get_t_fine();

    int32_t v_x1_u32r{};
    v_x1_u32r = (t_fine - ((int32_t)76800));
    v_x1_u32r = (((((adc_h << 14) - (((int32_t)calib.dig_h4) << 20) - (((int32_t)calib.dig_h5) * v_x1_u32r)) +
                   ((int32_t)16384)) >>
                  15) *
                 (((((((v_x1_u32r * ((int32_t)calib.dig_h6)) >> 10) *
                      (((v_x1_u32r * ((int32_t)calib.dig_h3)) >> 11) + ((int32_t)32768))) >>
                     10) +
                    ((int32_t)2097152)) *
                       ((int32_t)calib.dig_h2) +
                   8192) >>
                  14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) * ((int32_t)calib.dig_h1)) >> 4));
    v_x1_u32r = (v_x1_u32r < 0 ? 0 : v_x1_u32r);
    v_x1_u32r = (v_x1_u32r > 419430400 ? 419430400 : v_x1_u32r);
    return static_cast<uint32_t>(v_x1_u32r >> 12);
}

}  // namespace

int main()
{
    setup_hardware();
    sleep_ms(5'000);
    printf("Start environment sensor test...\n");

    if (not bme280_init())
    {
        while (true)
        {
            printf("Error during initialization. Check connections.\n");
            sleep_ms(1'000);
        }
    }

    while (true)
    {
        std::array<uint8_t, 8> data{};
        read_regs(kRegPressMsb, data.data(), 8);

        const auto adc_p = static_cast<int32_t>((data[0] << 12) | (data[1] << 4) | (data[2] >> 4));
        const auto adc_t = static_cast<int32_t>((data[3] << 12) | (data[4] << 4) | (data[5] >> 4));
        const auto adc_h = static_cast<int32_t>((data[6] << 8) | data[7]);

        const auto temp  = static_cast<float>(compensate_temp(adc_t));
        const auto press = static_cast<float>(compensate_pressure(adc_p));
        const auto hum   = static_cast<float>(compensate_humidity(adc_h));

        const auto temp_f  = temp / 100.0F;
        const auto press_f = press / 256.0F;
        const auto hum_f   = hum / 1024.0F;

        printf("Temperature: %.2f C | Pressure: %.2f hPa | Humidity: %.2f %%\n", temp_f, press_f / 100.0F, hum_f);

        sleep_ms(1'000);
    }

    return 0;
}
