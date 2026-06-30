#pragma once

#include "app/context.hpp"
#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "network/mqtt_client.hpp"

struct SensorTaskContext
{
    SensorController*     sensor_controller;
    IrrigationController* irrigation_controller;
    AppContext*           app_context;
    MqttClient*           mqtt_client;
};

void sensor_task(void* params);
