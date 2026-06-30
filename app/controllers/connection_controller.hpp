#pragma once

#include <cstdint>

#include "app/controllers/sensor_controller.hpp"
#include "network/wifi_driver.hpp"
#include "utils/types.hpp"

class ConnectionController final
{
public:
    ConnectionController()  = default;
    ~ConnectionController() = default;

    ConnectionController(const ConnectionController&)            = delete;
    ConnectionController& operator=(const ConnectionController&) = delete;
    ConnectionController(ConnectionController&&)                 = delete;
    ConnectionController& operator=(ConnectionController&&)      = delete;

    bool init();

    bool connect_sta(const WifiCredentials& creds);
    bool start_ap_and_serve(uint32_t             timeout_ms,
                            SensorController&    sensor_controller,
                            const volatile bool* cancel_flag = nullptr);

    bool is_connected() const;

    bool is_provisioning() const;

private:
    static uint32_t flash_storage_offset();

    bool initialized_  = false;
    bool connected_    = false;
    bool provisioning_ = false;

    WifiDriver wifi_driver_;
};
