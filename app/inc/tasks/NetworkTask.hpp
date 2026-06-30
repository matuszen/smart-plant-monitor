#pragma once

#include "AppContext.hpp"
#include "MQTTClient.hpp"

struct NetworkTaskContext
{
    MQTTClient* mqtt_client;
    AppContext* app_context;
};

void network_task(void* params);
