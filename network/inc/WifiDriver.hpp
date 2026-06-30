#pragma once

#include <cstdint>

class WifiDriver final
{
public:
    enum class Interface : uint8_t
    {
        Station,
        AccessPoint,
    };

    WifiDriver()  = default;
    ~WifiDriver() = default;

    WifiDriver(const WifiDriver&)            = delete;
    WifiDriver& operator=(const WifiDriver&) = delete;
    WifiDriver(WifiDriver&&)                 = delete;
    WifiDriver& operator=(WifiDriver&&)      = delete;

    bool init();

    bool        connect_sta(const char* ssid, const char* password, uint32_t timeout_ms);
    static void disconnect_sta();

    bool        start_ap(const char* ssid, const char* password);
    static void stop_ap();

    void        set_hostname(const char* hostname) const;
    static void log_ip_info(Interface interface);

private:
    bool initialized_ = false;
};
