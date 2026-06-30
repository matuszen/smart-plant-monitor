#pragma once

#include <FreeRTOS.h>
#include <task.h>

#include <cstdint>

inline constexpr UBaseType_t kButtonTaskPriority     = tskIDLE_PRIORITY + 4;
inline constexpr UBaseType_t kSensorTaskPriority     = tskIDLE_PRIORITY + 2;
inline constexpr UBaseType_t kNetworkTaskPriority    = tskIDLE_PRIORITY + 2;
inline constexpr UBaseType_t kIrrigationTaskPriority = tskIDLE_PRIORITY + 2;
inline constexpr UBaseType_t kLedTaskPriority        = tskIDLE_PRIORITY + 1;
inline constexpr UBaseType_t kWifiProvPriority       = tskIDLE_PRIORITY + 1;

inline constexpr uint16_t kSensorTaskStack     = 2048;
inline constexpr uint16_t kNetworkTaskStack    = 2048;
inline constexpr uint16_t kWifiProvStack       = 2048;
inline constexpr uint16_t kIrrigationTaskStack = 1024;
inline constexpr uint16_t kButtonTaskStack     = 768;
inline constexpr uint16_t kLedTaskStack        = 768;
