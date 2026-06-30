#pragma once

#include "app/context.hpp"
#include "app/controllers/connection_controller.hpp"
#include "network/mqtt_client.hpp"

struct WifiTaskContext
{
    ConnectionController* provisioner;
    MqttClient*           mqtt_client;
    AppContext*           app_context;
};

void wifi_provision_task(void* params);
