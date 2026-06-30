#include "network/wifi_driver.hpp"

#include <cyw43.h>
#include <cyw43_ll.h>
#include <lwip/ip4_addr.h>
#include <lwip/netif.h>
#include <pico/cyw43_arch.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "network/dhcp_server.h"

namespace
{

dhcp_server_t& dhcp_server()
{
    static dhcp_server_t instance{};
    return instance;
}

}  // namespace

bool WifiDriver::init()
{
    if (initialized_)
    {
        return true;
    }

    if (cyw43_arch_init() != 0) [[unlikely]]
    {
        printf("[WifiDriver] cyw43_arch_init failed\n");
        return false;
    }

    initialized_ = true;
    return true;
}

bool WifiDriver::connect_sta(const char* const ssid, const char* const password, const uint32_t timeout_ms)
{
    if (not init()) [[unlikely]]
    {
        return false;
    }

    cyw43_arch_enable_sta_mode();

    printf("[WifiDriver] Connecting to SSID '%s'...\n", ssid);
    const auto response = cyw43_arch_wifi_connect_timeout_ms(ssid, password, CYW43_AUTH_WPA2_AES_PSK, timeout_ms);
    if (response != 0) [[unlikely]]
    {
        printf("[WifiDriver] Connection attempt failed (%d)\n", response);
        return false;
    }

    printf("[WifiDriver] Connected to STA\n");
    log_ip_info(Interface::Station);
    return true;
}

void WifiDriver::disconnect_sta()
{
    cyw43_arch_disable_sta_mode();
}

bool WifiDriver::start_ap(const char* const ssid, const char* const password)
{
    if (not init()) [[unlikely]]
    {
        return false;
    }

    cyw43_arch_disable_sta_mode();
    printf("[WifiDriver] Starting AP '%s'...\n", ssid);
    cyw43_arch_enable_ap_mode(ssid, password, CYW43_AUTH_WPA2_AES_PSK);

    ip4_addr_t gw;
    ip4_addr_t mask;
    IP4_ADDR(&gw, 192, 168, 4, 1);
    IP4_ADDR(&mask, 255, 255, 255, 0);

    netif_set_addr(&cyw43_state.netif[CYW43_ITF_AP], &gw, &mask, &gw);

    dhcp_server_init(&dhcp_server(), &gw, &mask);
    printf("[WifiDriver] DHCP Server started at 192.168.4.1\n");

    log_ip_info(Interface::AccessPoint);
    return true;
}

void WifiDriver::stop_ap()
{
    dhcp_server_deinit(&dhcp_server());
    cyw43_arch_disable_ap_mode();
}

void WifiDriver::set_hostname(const char* const hostname) const
{
    if (not initialized_) [[unlikely]]
    {
        return;
    }
    netif_set_hostname(&cyw43_state.netif[CYW43_ITF_STA], hostname);
    netif_set_hostname(&cyw43_state.netif[CYW43_ITF_AP], hostname);
    printf("[WifiDriver] Hostname set to '%s'\n", hostname);
}

void WifiDriver::log_ip_info(const Interface interface)
{
    const auto* const nif =
        (interface == Interface::Station) ? &cyw43_state.netif[CYW43_ITF_STA] : &cyw43_state.netif[CYW43_ITF_AP];
    if (nif == nullptr) [[unlikely]]
    {
        return;
    }

    std::array<char, 16> ip_buf{};
    std::array<char, 16> gw_buf{};
    std::array<char, 16> mask_buf{};

    const auto* const ip_str = ip4addr_ntoa(netif_ip4_addr(nif));
    if (ip_str != nullptr)
    {
        std::strncpy(ip_buf.data(), ip_str, ip_buf.size() - 1);
    }
    const auto* const gw_str = ip4addr_ntoa(netif_ip4_gw(nif));
    if (gw_str != nullptr)
    {
        std::strncpy(gw_buf.data(), gw_str, gw_buf.size() - 1);
    }
    const auto* const mask_str = ip4addr_ntoa(netif_ip4_netmask(nif));
    if (mask_str != nullptr)
    {
        std::strncpy(mask_buf.data(), mask_str, mask_buf.size() - 1);
    }

    const char* const label = (interface == Interface::Station) ? "STA" : "AP";
    printf("[WifiDriver] %s IP=%s Gateway=%s Mask=%s\n",
           label,
           (ip_buf[0] != '\0') ? ip_buf.data() : "n/a",
           (gw_buf[0] != '\0') ? gw_buf.data() : "n/a",
           (mask_buf[0] != '\0') ? mask_buf.data() : "n/a");
}
