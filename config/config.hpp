#pragma once

#include <pico/stdlib.h>

#include <cstdint>
#include <string_view>

#include "utils/types.hpp"

namespace config
{

namespace system
{
inline constexpr std::string_view kVersion    = "1.0";
inline constexpr std::string_view kName       = "Smart Plant Monitor";
inline constexpr const char*      kIdentifier = "smart-plant-monitor";
}  // namespace system

namespace ap
{
inline constexpr const char* kDefaultSsid      = "PlantMonitor-Setup";
inline constexpr const char* kDefaultPass      = "plantsetup";
inline constexpr uint32_t    kSessionTimeoutMs = 600'000;
}  // namespace ap

namespace wifi
{
inline constexpr const char* kHostname    = system::kIdentifier;
inline constexpr const char* kDefaultSsid = "";
inline constexpr const char* kDefaultPass = "";
}  // namespace wifi

namespace mqtt
{
inline constexpr const char* kDefaultBrokerHost        = "homeassistant.local";
inline constexpr uint16_t    kDefaultBrokerPort        = 1883;
inline constexpr const char* kDefaultClientId          = system::kIdentifier;
inline constexpr const char* kDefaultUsername          = nullptr;
inline constexpr const char* kDefaultPassword          = nullptr;
inline constexpr const char* kDefaultDiscoveryPrefix   = "homeassistant";
inline constexpr const char* kDefaultBaseTopic         = "smartplant";
inline constexpr uint32_t    kDefaultPublishIntervalMs = 3'600'000;
inline constexpr uint32_t    kReconnectIntervalMs      = 5'000;
}  // namespace mqtt

inline constexpr uint8_t  kBme280I2cInstance = 0;
inline constexpr uint8_t  kBme280SdaPin      = 4;
inline constexpr uint8_t  kBme280SclPin      = 5;
inline constexpr uint32_t kBme280I2cBaudrate = 400'000;
inline constexpr uint8_t  kBme280I2cAddress  = 0x76;

inline constexpr uint8_t  kLightSensorI2cInstance = kBme280I2cInstance;
inline constexpr uint8_t  kLightSensorSdaPin      = kBme280SdaPin;
inline constexpr uint8_t  kLightSensorSclPin      = kBme280SclPin;
inline constexpr uint32_t kLightSensorI2cBaudrate = kBme280I2cBaudrate;
inline constexpr uint8_t  kLightSensorI2cAddress  = 0x23;

inline constexpr uint8_t  kSoilMoisturePowerUpPin   = 22;
inline constexpr uint32_t kSoilMoisturePowerUpMs    = 500;
inline constexpr uint8_t  kSoilMoistureAdcPin       = 26;
inline constexpr uint8_t  kSoilMoistureAdcChannel   = 0;
inline constexpr uint16_t kSoilDryValue             = 3'500;
inline constexpr uint16_t kSoilWetValue             = 1'500;
inline constexpr float    kSoilMoistureDryThreshold = 30.0;
inline constexpr float    kSoilMoistureWetThreshold = 70.0;

inline constexpr uint8_t  kWaterLevelI2cInstance     = 1;
inline constexpr uint8_t  kWaterLevelSdaPin          = 18;
inline constexpr uint8_t  kWaterLevelSclPin          = 19;
inline constexpr uint32_t kWaterLevelI2cBaudrate     = 100'000;
inline constexpr uint8_t  kWaterLevelLowAddr         = 0x77;
inline constexpr uint8_t  kWaterLevelHighAddr        = 0x78;
inline constexpr uint8_t  kWaterLevelTouchThreshold  = 100;
inline constexpr uint8_t  kWaterLevelSectionHeightMm = 5;
inline constexpr uint8_t  kWaterLevelTotalSections   = 20;
inline constexpr uint8_t  kWaterLevelReadDelayMs     = 10;
inline constexpr uint8_t  kWaterLevelWakeRetries     = 8;
inline constexpr uint16_t kWaterLevelWakeDelayMs     = 50;
inline constexpr uint8_t  kWaterLevelWakeMinSignal   = 5;
inline constexpr uint8_t  kWaterLevelPowerPin        = 14;

inline constexpr uint8_t kPumpControlPin = 2;

inline constexpr uint8_t kLedStatusPin  = 1;
inline constexpr uint8_t kLedNetworkPin = 3;
inline constexpr uint8_t kLedErrorPin   = 7;

inline constexpr uint8_t  kButtonPin      = 0;
inline constexpr uint32_t kButtonApMinMs  = 3'000;
inline constexpr uint32_t kButtonRebootMs = 5'000;

inline constexpr uint32_t kMinWateringDurationMs     = 3'000;
inline constexpr uint32_t kMaxWateringDurationMs     = 3'000;
inline constexpr uint32_t kDefaultWateringDurationMs = 3'000;
inline constexpr uint32_t kWateringCooldownMs        = 15'000;
inline constexpr uint32_t kIrrigationActiveTickMs    = 200;

inline constexpr uint32_t kEvapoMaxSleepMs        = 86'400'000;
inline constexpr double   kEvapoMinDropPerHourPct = 0.05;

inline constexpr bool     kEnableSerialDebug = true;
inline constexpr uint32_t kInitialDelayMs    = 5'000;
inline constexpr uint32_t kWatchdogDelayMs   = 10'000;

inline constexpr uint32_t       kDefaultSensorReadIntervalMs = 3'600'000;
inline constexpr IrrigationMode kDefaultIrrigationMode       = IrrigationMode::Evapotranspiration;

}  // namespace config
