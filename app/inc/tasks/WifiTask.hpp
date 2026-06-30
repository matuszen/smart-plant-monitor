#pragma once

#include "AppContext.hpp"
#include "ConnectionController.hpp"
#include "MQTTClient.hpp"

struct WifiTaskContext
{
    ConnectionController* provisioner;
    MQTTClient*           mqtt_client;
    AppContext*           app_context;
};

void wifi_provision_task(void* params);
