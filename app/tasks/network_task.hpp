#pragma once

#include "app/context.hpp"
#include "network/mqtt_client.hpp"

struct NetworkTaskContext
{
    MqttClient* mqtt_client;
    AppContext* app_context;
};

void network_task(void* params);
