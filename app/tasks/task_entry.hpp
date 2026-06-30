#pragma once

#include "app/controllers/connection_controller.hpp"
#include "app/controllers/irrigation_controller.hpp"
#include "network/mqtt_client.hpp"

void start_app_tasks(IrrigationController& irrigation_controller,
                     MqttClient&           mqtt_client,
                     ConnectionController& connection_controller);
