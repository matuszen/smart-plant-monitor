#pragma once

#include "AppContext.hpp"
#include "IrrigationController.hpp"
#include "MQTTClient.hpp"
#include "SensorController.hpp"

struct SensorTaskContext
{
    SensorController*     sensor_controller;
    IrrigationController* irrigation_controller;
    AppContext*           app_context;
    MQTTClient*           mqtt_client;
};

void sensor_task(void* params);
