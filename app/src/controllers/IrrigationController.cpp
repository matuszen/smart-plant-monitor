#include "IrrigationController.hpp"
#include "SensorController.hpp"

#include "Common.hpp"
#include "Config.hpp"
#include "Types.hpp"
#include "portmacrocommon.h"

#include <hardware/gpio.h>
#include <pico/time.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

IrrigationController::IrrigationController(SensorController& sensorController) : sensorController_(sensorController)
{
}

IrrigationController::~IrrigationController()
{
  if (initialized_)
  {
    stopWatering();
  }
}

auto IrrigationController::getMode() const -> IrrigationMode
{
  return mode_;
}

auto IrrigationController::isInitialized() const -> bool
{
  return initialized_ and mutex_ != nullptr;
}

auto IrrigationController::isWatering() const -> bool
{
  return isInitialized() and isWatering_;
}

auto IrrigationController::init() -> bool
{
  if (initialized_)
  {
    return true;
  }

  printf("[IrrigationController] Initializing...\n");

  mutex_ = xSemaphoreCreateRecursiveMutex();
  if (mutex_ == nullptr) [[unlikely]]
  {
    printf("[IrrigationController] Failed to create mutex!\n");
    return false;
  }

  gpio_init(Config::PUMP_CONTROL_PIN);
  gpio_set_dir(Config::PUMP_CONTROL_PIN, GPIO_OUT);
  activateWaterPump(false);

  initialized_ = true;
  printf("[IrrigationController] Initialization complete\n");
  return true;
}

void IrrigationController::update(const SensorData& sensorData)
{
  if (not isInitialized()) [[unlikely]]
  {
    return;
  }

  xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

  lastSensorData_ = sensorData;
  sleepHintMs_    = Config::IRRIGATION_ACTIVE_TICK_MS;

  if (mode_ == IrrigationMode::HUMIDITY)
  {
    handleHumidityBasedMode(sensorData);
  }

  if (mode_ == IrrigationMode::EVAPOTRANSPIRATION)
  {
    handleEvapotranspirationMode(sensorData);
  }

  checkWateringTimeout();

  xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::checkWateringTimeout()
{
  if (not isInitialized()) [[unlikely]]
  {
    return;
  }

  xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);
  if (not isWatering())
  {
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  const auto waterLevel = sensorController_.readWaterLevel();
  if (waterLevel.isEmpty())
  {
    printf("[IrrigationController] Emergency stop: Water empty!\n");
    stopWatering();
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  const auto now = Utils::getTimeSinceBoot();
  if ((now - wateringStartTime_) >= wateringDuration_)
  {
    printf("[IrrigationController] Watering duration elapsed, stopping\n");
    stopWatering();
  }
  xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::startWatering(const uint32_t durationMs)
{
  if (not isInitialized()) [[unlikely]]
  {
    return;
  }

  xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

  if (isWatering())
  {
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  const auto waterLevel = sensorController_.readWaterLevel();
  if (waterLevel.isEmpty())
  {
    printf("[IrrigationController] Cannot start watering: Tank is empty!\n");
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  if (not canStartWatering())
  {
    printf("[IrrigationController] Cannot start watering (cooldown period)\n");
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  wateringDuration_ = std::clamp(durationMs, Config::MIN_WATERING_DURATION_MS, Config::MAX_WATERING_DURATION_MS);

  isWatering_        = true;
  wateringStartTime_ = Utils::getTimeSinceBoot();
  sleepHintMs_       = Config::IRRIGATION_ACTIVE_TICK_MS;

  printf("[%u]Turning water pump ON...\n", wateringStartTime_);
  printf("[IrrigationController] Starting watering for %u ms\n", wateringDuration_);

  activateWaterPump(true);

  xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::stopWatering()
{
  if (not isInitialized()) [[unlikely]]
  {
    return;
  }

  xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

  if (not isWatering())
  {
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  isWatering_       = false;
  lastWateringTime_ = Utils::getTimeSinceBoot();
  sleepHintMs_      = Config::IRRIGATION_ACTIVE_TICK_MS;

  printf("[%u]Turning water pump OFF...\n", lastWateringTime_);
  printf("[IrrigationController] Stopping watering\n");

  activateWaterPump(false);

  xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::setMode(const IrrigationMode mode)
{
  if (not isInitialized()) [[unlikely]]
  {
    mode_ = mode;
    return;
  }

  xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

  if (mode_ == mode)
  {
    xSemaphoreGiveRecursive(mutex_);
    return;
  }

  printf("[IrrigationController] Changing mode to %d\n", static_cast<int>(mode));

  if (mode == IrrigationMode::OFF and isWatering_)
  {
    stopWatering();
  }

  mode_ = mode;
  xSemaphoreGiveRecursive(mutex_);
}

auto IrrigationController::nextSleepHintMs() const -> uint32_t
{
  if (isWatering())
  {
    return Config::IRRIGATION_ACTIVE_TICK_MS;
  }
  return sleepHintMs_;
}

void IrrigationController::activateWaterPump(const bool enable)
{
  gpio_put(Config::PUMP_CONTROL_PIN, enable);
}

auto IrrigationController::shouldStartWatering() const -> bool
{
  if (not sensorController_.isInitialized())
  {
    return false;
  }

  const auto soilData = sensorController_.readSoilMoisture();
  if (not soilData.valid) [[unlikely]]
  {
    return false;
  }

  const auto waterLevel = sensorController_.readWaterLevel();
  if (not waterLevel.isValid()) [[unlikely]]
  {
    return false;
  }
  if (waterLevel.isLow())
  {
    return false;
  }

  return soilData.percentage < Config::SOIL_MOISTURE_DRY_THRESHOLD;
}

auto IrrigationController::canStartWatering() const -> bool
{
  if (lastWateringTime_ == 0)
  {
    return true;
  }

  const auto now           = Utils::getTimeSinceBoot();
  const auto timeSinceLast = now - lastWateringTime_;

  return timeSinceLast >= Config::WATERING_COOLDOWN_MS;
}

void IrrigationController::handleHumidityBasedMode(const SensorData& sensorData)
{
  if (isWatering())
  {
    if (sensorData.soil.valid and sensorData.soil.percentage >= Config::SOIL_MOISTURE_WET_THRESHOLD)
    {
      printf("[IrrigationController] Soil moisture sufficient, stopping early\n");
      stopWatering();
    }
    return;
  }

  if (shouldStartWatering() and canStartWatering())
  {
    startWatering();
  }
}

void IrrigationController::handleEvapotranspirationMode(const SensorData& sensorData)
{
  const auto& env        = sensorData.environment;
  const auto& soil       = sensorData.soil;
  const auto& waterLevel = sensorData.water;

  if (isWatering())
  {
    if (soil.isValid() and soil.percentage >= Config::SOIL_MOISTURE_WET_THRESHOLD)
    {
      printf("[IrrigationController] Soil moisture sufficient, stopping early\n");
      stopWatering();
    }
    return;
  }

  if ((not env.isValid()) or (not soil.isValid())) [[unlikely]]
  {
    handleHumidityBasedMode(sensorData);
    return;
  }

  if ((not waterLevel.isValid()) or waterLevel.isLow())
  {
    return;
  }

  lastSoilPercentage_ = soil.percentage;

  if (soil.percentage < Config::SOIL_MOISTURE_DRY_THRESHOLD)
  {
    startWatering();
    return;
  }

  const auto dropPerHour = computeEvapoLossPerHour(env);
  if (dropPerHour <= 0.0F)
  {
    sleepHintMs_ = Config::EVAPO_MAX_SLEEP_MS;
    return;
  }

  const auto marginPct        = soil.percentage - Config::SOIL_MOISTURE_DRY_THRESHOLD;
  const auto hoursUntilDry    = marginPct / dropPerHour;
  const auto projectedSleepMs = hoursUntilDry * 3'600'000.0;
  const auto clampedSleepMs   = std::clamp(projectedSleepMs, static_cast<double>(Config::IRRIGATION_ACTIVE_TICK_MS),
                                           static_cast<double>(Config::EVAPO_MAX_SLEEP_MS));

  sleepHintMs_ = static_cast<uint32_t>(clampedSleepMs);

  printf("[IrrigationController] ET forecast: %.2f%%/h, next check in %u ms\n", dropPerHour, sleepHintMs_);
}

auto IrrigationController::computeEvapoLossPerHour(const EnvironmentData& env) -> float
{
  const auto tempC    = env.temperature;
  const auto humidity = std::clamp(env.humidity, 0.0F, 100.0F);

  const auto satVapor = 0.6108F * std::exp((17.27F * tempC) / (tempC + 237.3F));
  const auto vpd      = satVapor * (1.0F - (humidity / 100.0F));

  const auto pressureK      = env.pressure * 0.001F;
  const auto pressureFactor = std::max(0.7F, pressureK / 101.325F);

  return std::max(0.0F, (0.12F + 0.45F * vpd) * pressureFactor);
}
