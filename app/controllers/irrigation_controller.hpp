#pragma once

#include <FreeRTOS.h>
#include <semphr.h>

#include <cstdint>

#include "app/controllers/sensor_controller.hpp"
#include "config/config.hpp"
#include "utils/types.hpp"

class IrrigationController final
{
public:
    explicit IrrigationController(SensorController& sensor_controller);
    ~IrrigationController();

    IrrigationController(const IrrigationController&)            = delete;
    IrrigationController& operator=(const IrrigationController&) = delete;
    IrrigationController(IrrigationController&&)                 = delete;
    IrrigationController& operator=(IrrigationController&&)      = delete;

    bool init();
    void update(const SensorData& sensor_data);
    void check_watering_timeout();

    void start_watering(uint32_t duration_ms = config::kDefaultWateringDurationMs);
    void stop_watering();

    void           set_mode(IrrigationMode mode);
    IrrigationMode get_mode() const;

    bool is_watering() const;

    bool is_initialized() const;

    uint32_t next_sleep_hint_ms() const;

private:
    bool              initialized_          = false;
    bool              is_watering_          = false;
    float             last_soil_percentage_ = config::kSoilMoistureWetThreshold;
    uint32_t          watering_start_time_  = 0;
    uint32_t          last_watering_time_   = 0;
    uint32_t          watering_duration_    = config::kDefaultWateringDurationMs;
    uint32_t          sleep_hint_ms_        = config::kIrrigationActiveTickMs;
    IrrigationMode    mode_                 = IrrigationMode::Evapotranspiration;
    SemaphoreHandle_t mutex_                = nullptr;
    SensorController& sensor_controller_;
    SensorData        last_sensor_data_;

    bool        can_start_watering() const;
    bool        should_start_watering() const;
    static void activate_water_pump(bool enable);

    void         handle_humidity_based_mode(const SensorData& data);
    void         handle_evapotranspiration_mode(const SensorData& data);
    static float compute_evapo_loss_per_hour(const EnvironmentData& env);
};
