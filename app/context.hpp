#pragma once

#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>

#include <array>
#include <cstdint>

#include "utils/types.hpp"

enum class WifiCommand : uint8_t
{
    StartProvisioning,
    Reboot,
};

enum class NetworkLedState : uint8_t
{
    Off,
    Connecting,
    Provisioning,
    Connected,
    MqttConnected,
};

struct LedSharedState
{
    bool sensor_error = false;
    bool wifi_error   = false;
    bool activity     = false;

    NetworkLedState network = NetworkLedState::Off;

    bool is_error() const;
};

struct AppMessage
{
    enum class MessageType : uint8_t
    {
        SensorData,
        ActivityLog
    } type = MessageType::SensorData;

    SensorData sensor_data;

    bool is_watering  = false;
    bool force_update = false;

    std::array<char, 64> activity_text{};
};

struct AppContext
{
    QueueHandle_t     wifi_command_queue = nullptr;
    QueueHandle_t     sensor_data_queue  = nullptr;
    SemaphoreHandle_t led_state_mutex    = nullptr;

    LedSharedState led_state;

    volatile bool ap_active = false;
    volatile bool ap_cancel = false;

    void           set_network_led_state(NetworkLedState state);
    void           set_sensor_error(bool on);
    void           set_wifi_error(bool on);
    void           set_activity_led_state(bool on);
    LedSharedState read_led_state() const;
};
