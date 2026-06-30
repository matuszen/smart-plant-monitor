#include "app/context.hpp"

#include <FreeRTOS.h>
#include <semphr.h>

bool LedSharedState::is_error() const
{
    return sensor_error or wifi_error;
}

void AppContext::set_network_led_state(const NetworkLedState state)
{
    if (led_state_mutex == nullptr) [[unlikely]]
    {
        return;
    }
    xSemaphoreTake(led_state_mutex, portMAX_DELAY);
    led_state.network = state;
    xSemaphoreGive(led_state_mutex);
}

void AppContext::set_sensor_error(const bool on)
{
    if (led_state_mutex == nullptr) [[unlikely]]
    {
        return;
    }
    xSemaphoreTake(led_state_mutex, portMAX_DELAY);
    led_state.sensor_error = on;
    xSemaphoreGive(led_state_mutex);
}

void AppContext::set_wifi_error(const bool on)
{
    if (led_state_mutex == nullptr) [[unlikely]]
    {
        return;
    }
    xSemaphoreTake(led_state_mutex, portMAX_DELAY);
    led_state.wifi_error = on;
    xSemaphoreGive(led_state_mutex);
}

void AppContext::set_activity_led_state(const bool on)
{
    if (led_state_mutex == nullptr) [[unlikely]]
    {
        return;
    }
    xSemaphoreTake(led_state_mutex, portMAX_DELAY);
    led_state.activity = on;
    xSemaphoreGive(led_state_mutex);
}

LedSharedState AppContext::read_led_state() const
{
    if (led_state_mutex == nullptr) [[unlikely]]
    {
        return LedSharedState{};
    }

    xSemaphoreTake(led_state_mutex, portMAX_DELAY);
    const auto snapshot = led_state;
    xSemaphoreGive(led_state_mutex);
    return snapshot;
}
