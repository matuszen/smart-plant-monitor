#include "app/controllers/irrigation_controller.hpp"

#include <hardware/gpio.h>
#include <pico/time.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "app/controllers/sensor_controller.hpp"
#include "config/config.hpp"
#include "utils/common.hpp"
#include "utils/types.hpp"

IrrigationController::IrrigationController(SensorController& sensor_controller)
    : sensor_controller_(sensor_controller)
{}

IrrigationController::~IrrigationController()
{
    if (initialized_)
    {
        stop_watering();
    }
}

IrrigationMode IrrigationController::get_mode() const
{
    return mode_;
}

bool IrrigationController::is_initialized() const
{
    return initialized_ and mutex_ != nullptr;
}

bool IrrigationController::is_watering() const
{
    return is_initialized() and is_watering_;
}

bool IrrigationController::init()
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

    gpio_init(config::kPumpControlPin);
    gpio_set_dir(config::kPumpControlPin, GPIO_OUT);
    activate_water_pump(false);

    initialized_ = true;
    printf("[IrrigationController] Initialization complete\n");
    return true;
}

void IrrigationController::update(const SensorData& sensor_data)
{
    if (not is_initialized()) [[unlikely]]
    {
        return;
    }

    xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

    last_sensor_data_ = sensor_data;
    sleep_hint_ms_    = config::kIrrigationActiveTickMs;

    if (mode_ == IrrigationMode::Humidity)
    {
        handle_humidity_based_mode(sensor_data);
    }

    if (mode_ == IrrigationMode::Evapotranspiration)
    {
        handle_evapotranspiration_mode(sensor_data);
    }

    check_watering_timeout();

    xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::check_watering_timeout()
{
    if (not is_initialized()) [[unlikely]]
    {
        return;
    }

    xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);
    if (not is_watering())
    {
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    const auto water_level = sensor_controller_.read_water_level();
    if (water_level.is_empty())
    {
        printf("[IrrigationController] Emergency stop: Water empty!\n");
        stop_watering();
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    const auto now = utils::get_time_since_boot();
    if ((now - watering_start_time_) >= watering_duration_)
    {
        printf("[IrrigationController] Watering duration elapsed, stopping\n");
        stop_watering();
    }
    xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::start_watering(const uint32_t duration_ms)
{
    if (not is_initialized()) [[unlikely]]
    {
        return;
    }

    xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

    if (is_watering())
    {
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    const auto water_level = sensor_controller_.read_water_level();
    if (water_level.is_empty())
    {
        printf("[IrrigationController] Cannot start watering: Tank is empty!\n");
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    if (not can_start_watering())
    {
        printf("[IrrigationController] Cannot start watering (cooldown period)\n");
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    watering_duration_ = std::clamp(duration_ms, config::kMinWateringDurationMs, config::kMaxWateringDurationMs);

    is_watering_         = true;
    watering_start_time_ = utils::get_time_since_boot();
    sleep_hint_ms_       = config::kIrrigationActiveTickMs;

    printf("[%u]Turning water pump ON...\n", watering_start_time_);
    printf("[IrrigationController] Starting watering for %u ms\n", watering_duration_);

    activate_water_pump(true);

    xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::stop_watering()
{
    if (not is_initialized()) [[unlikely]]
    {
        return;
    }

    xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);

    if (not is_watering())
    {
        xSemaphoreGiveRecursive(mutex_);
        return;
    }

    is_watering_        = false;
    last_watering_time_ = utils::get_time_since_boot();
    sleep_hint_ms_      = config::kIrrigationActiveTickMs;

    printf("[%u]Turning water pump OFF...\n", last_watering_time_);
    printf("[IrrigationController] Stopping watering\n");

    activate_water_pump(false);

    xSemaphoreGiveRecursive(mutex_);
}

void IrrigationController::set_mode(const IrrigationMode mode)
{
    if (not is_initialized()) [[unlikely]]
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

    if (mode == IrrigationMode::Off and is_watering_)
    {
        stop_watering();
    }

    mode_ = mode;
    xSemaphoreGiveRecursive(mutex_);
}

uint32_t IrrigationController::next_sleep_hint_ms() const
{
    if (is_watering())
    {
        return config::kIrrigationActiveTickMs;
    }
    return sleep_hint_ms_;
}

void IrrigationController::activate_water_pump(const bool enable)
{
    gpio_put(config::kPumpControlPin, enable);
}

bool IrrigationController::should_start_watering() const
{
    if (not sensor_controller_.is_initialized())
    {
        return false;
    }

    const auto soil_data = sensor_controller_.read_soil_moisture();
    if (not soil_data.valid) [[unlikely]]
    {
        return false;
    }

    const auto water_level = sensor_controller_.read_water_level();
    if (not water_level.is_valid()) [[unlikely]]
    {
        return false;
    }
    if (water_level.is_low())
    {
        return false;
    }

    return soil_data.percentage < config::kSoilMoistureDryThreshold;
}

bool IrrigationController::can_start_watering() const
{
    if (last_watering_time_ == 0)
    {
        return true;
    }

    const auto now             = utils::get_time_since_boot();
    const auto time_since_last = now - last_watering_time_;

    return time_since_last >= config::kWateringCooldownMs;
}

void IrrigationController::handle_humidity_based_mode(const SensorData& sensor_data)
{
    if (is_watering())
    {
        if (sensor_data.soil.valid and sensor_data.soil.percentage >= config::kSoilMoistureWetThreshold)
        {
            printf("[IrrigationController] Soil moisture sufficient, stopping early\n");
            stop_watering();
        }
        return;
    }

    if (should_start_watering() and can_start_watering())
    {
        start_watering();
    }
}

void IrrigationController::handle_evapotranspiration_mode(const SensorData& sensor_data)
{
    const auto& env         = sensor_data.environment;
    const auto& soil        = sensor_data.soil;
    const auto& water_level = sensor_data.water;

    if (is_watering())
    {
        if (soil.is_valid() and soil.percentage >= config::kSoilMoistureWetThreshold)
        {
            printf("[IrrigationController] Soil moisture sufficient, stopping early\n");
            stop_watering();
        }
        return;
    }

    if ((not env.is_valid()) or (not soil.is_valid())) [[unlikely]]
    {
        handle_humidity_based_mode(sensor_data);
        return;
    }

    if ((not water_level.is_valid()) or water_level.is_low())
    {
        return;
    }

    last_soil_percentage_ = soil.percentage;

    if (soil.percentage < config::kSoilMoistureDryThreshold)
    {
        start_watering();
        return;
    }

    const auto drop_per_hour = compute_evapo_loss_per_hour(env);
    if (drop_per_hour <= 0.0F)
    {
        sleep_hint_ms_ = config::kEvapoMaxSleepMs;
        return;
    }

    const auto margin_pct         = soil.percentage - config::kSoilMoistureDryThreshold;
    const auto hours_until_dry    = margin_pct / drop_per_hour;
    const auto projected_sleep_ms = hours_until_dry * 3'600'000.0;
    const auto clamped_sleep_ms   = std::clamp(projected_sleep_ms,
                                             static_cast<double>(config::kIrrigationActiveTickMs),
                                             static_cast<double>(config::kEvapoMaxSleepMs));

    sleep_hint_ms_ = static_cast<uint32_t>(clamped_sleep_ms);

    printf("[IrrigationController] ET forecast: %.2f%%/h, next check in %u ms\n", drop_per_hour, sleep_hint_ms_);
}

float IrrigationController::compute_evapo_loss_per_hour(const EnvironmentData& env)
{
    const auto temp_c   = env.temperature;
    const auto humidity = std::clamp(env.humidity, 0.0F, 100.0F);

    const auto sat_vapor = 0.6108F * std::exp((17.27F * temp_c) / (temp_c + 237.3F));
    const auto vpd       = sat_vapor * (1.0F - (humidity / 100.0F));

    const auto pressure_k      = env.pressure * 0.001F;
    const auto pressure_factor = std::max(0.7F, pressure_k / 101.325F);

    return std::max(0.0F, (0.12F + 0.45F * vpd) * pressure_factor);
}
