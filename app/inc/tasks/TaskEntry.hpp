#pragma once

#include "ConnectionController.hpp"
#include "IrrigationController.hpp"
#include "MQTTClient.hpp"

void start_app_tasks(IrrigationController& irrigation_controller,
                     MQTTClient&           mqtt_client,
                     ConnectionController& connection_controller);
