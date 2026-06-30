#pragma once

#include <array>
#include <concepts>
#include <cstdint>
#include <type_traits>

template <typename T>
concept SensorValue = std::is_arithmetic_v<T> and std::copyable<T>;

struct WifiCredentials
{
    std::array<char, 33> ssid  = {};
    std::array<char, 65> pass  = {};
    bool                 valid = false;
};

struct MqttConfig
{
    std::array<char, 64> broker_host         = {};
    uint16_t             broker_port         = 1883;
    std::array<char, 32> client_id           = {};
    std::array<char, 32> username            = {};
    std::array<char, 32> password            = {};
    std::array<char, 32> discovery_prefix    = {};
    std::array<char, 32> base_topic          = {};
    uint32_t             publish_interval_ms = 3'600'000;
    bool                 enabled             = true;
};

struct ApConfig
{
    std::array<char, 33> ssid = {};
    std::array<char, 65> pass = {};
};

enum class IrrigationMode : uint8_t
{
    Off,
    Manual,
    Timer,
    Humidity,
    Evapotranspiration,
};

enum class SystemStatus : uint8_t
{
    Initializing,
    Ready,
    Watering,
    Error,
    LowWater,
};

struct SystemConfig
{
    WifiCredentials wifi;
    ApConfig        ap;
    MqttConfig      mqtt;
    uint32_t        sensor_read_interval_ms = 3'600'000;
    IrrigationMode  irrigation_mode         = IrrigationMode::Evapotranspiration;
};

struct EnvironmentData
{
    float temperature = 0.0F;
    float humidity    = 0.0F;
    float pressure    = 0.0F;
    bool  valid       = false;

    constexpr bool is_valid() const { return valid; }
};

struct SoilMoistureData
{
    float    percentage = 0.0F;
    uint16_t raw_value  = 0;
    bool     valid      = false;

    constexpr bool is_valid() const { return valid; }
    constexpr bool is_dry() const { return valid and percentage < 30.0F; }
    constexpr bool is_wet() const { return valid and percentage > 70.0F; }
};

struct LightLevelData
{
    uint16_t raw_value = 0;
    float    lux       = 0.0F;
    bool     valid     = false;

    constexpr bool is_valid() const { return valid; }
};

struct WaterLevelData
{
    float    percentage      = 0.0F;
    uint16_t active_sections = 0;
    bool     valid           = false;

    constexpr bool is_valid() const { return valid; }
    constexpr bool is_empty() const { return valid and percentage < 10.0F; }
    constexpr bool is_low() const { return valid and percentage < 25.0F; }
    constexpr bool is_full() const { return valid and percentage > 80.0F; }
};

struct SensorData
{
    EnvironmentData  environment;
    LightLevelData   light;
    SoilMoistureData soil;
    WaterLevelData   water;
    uint32_t         timestamp = 0;

    constexpr bool all_valid() const
    {
        return environment.is_valid() and soil.is_valid() and light.is_valid() and water.is_valid();
    }
};
