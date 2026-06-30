#include "app/controllers/connection_controller.hpp"

#include <FreeRTOS.h>
#include <boards/pico2_w.h>
#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>
#include <hardware/sync.h>
#include <hardware/watchdog.h>
#include <lwip/def.h>
#include <lwip/inet.h>
#include <lwip/ip4_addr.h>
#include <lwip/netif.h>
#include <lwip/sockets.h>
#include <pico/time.h>
#include <projdefs.h>
#include <sys/_timeval.h>
#include <sys/select.h>
#include <task.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "app/controllers/sensor_controller.hpp"
#include "config/config.hpp"
#include "network/wifi_driver.hpp"
#include "utils/common.hpp"
#include "utils/flash_manager.hpp"
#include "utils/types.hpp"
#include "web/provision_page.html"

namespace
{

inline constexpr uint32_t kWifiConnectTimeoutMs = 30'000;

bool send_all(const int32_t client, const std::span<const char> data)
{
    size_t sent = 0;
    while (sent < data.size())
    {
        const auto remaining  = data.subspan(sent);
        const auto chunk_size = std::min(remaining.size(), 1'024U);
        const auto rc         = lwip_send(client, remaining.data(), chunk_size, 0);
        if (rc < 0)
        {
            printf("[wifi] send failed (%d) after %zu/%zu bytes\n", rc, sent, data.size());
            return false;
        }
        sent += static_cast<size_t>(rc);
    }
    return true;
}

void send_response(const int32_t client, const std::string_view body, const char* const content_type = "text/html")
{
    printf("[wifi] Sending response (%zu bytes)...\n", body.size());
    std::array<char, 256> header{};
    const auto            len =
        std::snprintf(header.data(),
                      header.size(),
                      "HTTP/1.1 200 OK\r\n_content-Type: %s\r\n_content-Length: %zu\r\n_connection: close\r\n\r\n",
                      content_type,
                      body.size());

    const auto header_ok = send_all(client, std::span<const char>(header.data(), static_cast<size_t>(len)));
    const auto body_ok   = body.empty() ? true : send_all(client, std::span<const char>(body.data(), body.size()));

    if (header_ok and body_ok)
    {
        printf("[wifi] Response sent\n");
    }
    else
    {
        printf("[wifi] Response incomplete\n");
    }
}

std::string config_to_json(const SystemConfig& cfg)
{
    std::array<char, 2048> buf{};
    (void)std::snprintf(buf.data(),
                        buf.size(),
                        "{"
                        "\"wifi_ssid\":\"%s\","
                        "\"wifi_pass\":\"%s\","
                        "\"ap_ssid\":\"%s\","
                        "\"ap_pass\":\"%s\","
                        "\"mqtt_host\":\"%s\","
                        "\"mqtt_port\":%d,"
                        "\"mqtt_client_id\":\"%s\","
                        "\"mqtt_user\":\"%s\","
                        "\"mqtt_pass\":\"%s\","
                        "\"mqtt_prefix\":\"%s\","
                        "\"mqtt_topic\":\"%s\","
                        "\"mqtt_interval\":%u,"
                        "\"sensor_interval\":%u,"
                        "\"irrigation_mode\":%d"
                        "}",
                        cfg.wifi.ssid.data(),
                        cfg.wifi.pass.data(),
                        cfg.ap.ssid.data(),
                        cfg.ap.pass.data(),
                        cfg.mqtt.broker_host.data(),
                        cfg.mqtt.broker_port,
                        cfg.mqtt.client_id.data(),
                        cfg.mqtt.username.data(),
                        cfg.mqtt.password.data(),
                        cfg.mqtt.discovery_prefix.data(),
                        cfg.mqtt.base_topic.data(),
                        cfg.mqtt.publish_interval_ms / 1000,
                        cfg.sensor_read_interval_ms / 1000,
                        static_cast<int>(cfg.irrigation_mode));
    return {buf.data()};
}

std::string sensors_to_json(SensorController& sm)
{
    const auto data = sm.read_all_sensors();

    std::array<char, 512> buf{};
    (void)std::snprintf(buf.data(),
                        buf.size(),
                        "{"
                        "\"Temperature\":\"%.1f C\","
                        "\"Humidity\":\"%.1f %% \","
                        "\"Pressure\":\"%.1f hPa\","
                        "\"Soil Moisture\":\"%.1f %%\","
                        "\"Water Level\":\"%.1f %%\","
                        "\"Light\":\"%.1f lux\""
                        "}",
                        static_cast<double>(data.environment.temperature),
                        static_cast<double>(data.environment.humidity),
                        static_cast<double>(data.environment.pressure),
                        static_cast<double>(data.soil.percentage),
                        static_cast<double>(data.water.percentage),
                        static_cast<double>(data.light.lux));
    return {buf.data()};
}

std::string get_json_value(const std::string_view json, const std::string_view key)
{
    const auto key_str = "\"" + std::string(key) + "\"";
    const auto key_pos = json.find(key_str);
    if (key_pos == std::string::npos)
    {
        return "";
    }
    const auto colon_pos = json.find(':', key_pos);
    if (colon_pos == std::string::npos)
    {
        return "";
    }
    const auto value_start = json.find_first_not_of(" \t\n\r", colon_pos + 1);
    if (value_start == std::string::npos)
    {
        return "";
    }

    if (json[value_start] == '"')
    {
        const auto value_end = json.find('"', value_start + 1);
        return std::string(json.substr(value_start + 1, value_end - value_start - 1));
    }

    const auto value_end = json.find_first_of(",}", value_start);
    return std::string(json.substr(value_start, value_end - value_start));
}

void update_config_from_json(SystemConfig& cfg, const std::string_view json)
{
    const auto copy_str = [&](auto& dest, const std::string_view key) -> auto {
        const auto val = get_json_value(json, key);
        if (not val.empty())
        {
            std::strncpy(dest.data(), val.c_str(), dest.size() - 1);
        }
    };

    const auto copy_int = [&](auto& dest, const std::string_view key) -> auto {
        const auto val = get_json_value(json, key);
        if (not val.empty())
        {
            dest = static_cast<std::remove_reference_t<decltype(dest)>>(std::strtoul(val.c_str(), nullptr, 10));
        }
    };

    copy_str(cfg.wifi.ssid, "wifi_ssid");
    copy_str(cfg.wifi.pass, "wifi_pass");
    cfg.wifi.valid = cfg.wifi.ssid[0] != '\0';

    copy_str(cfg.ap.ssid, "ap_ssid");
    copy_str(cfg.ap.pass, "ap_pass");

    copy_str(cfg.mqtt.broker_host, "mqtt_host");
    copy_int(cfg.mqtt.broker_port, "mqtt_port");
    copy_str(cfg.mqtt.client_id, "mqtt_client_id");
    copy_str(cfg.mqtt.username, "mqtt_user");
    copy_str(cfg.mqtt.password, "mqtt_pass");
    copy_str(cfg.mqtt.discovery_prefix, "mqtt_prefix");
    copy_str(cfg.mqtt.base_topic, "mqtt_topic");
    copy_int(cfg.mqtt.publish_interval_ms, "mqtt_interval");
    cfg.mqtt.publish_interval_ms *= 1000;

    copy_int(cfg.sensor_read_interval_ms, "sensor_interval");
    cfg.sensor_read_interval_ms *= 1000;

    const auto mode_str = get_json_value(json, "irrigation_mode");
    if (not mode_str.empty())
    {
        cfg.irrigation_mode = static_cast<IrrigationMode>(std::stoi(mode_str));
    }
}

bool handle_client_request(const int32_t client, SystemConfig& config, bool& reboot_requested, SensorController& sm)
{
    std::array<char, 2048> buf{};

    const auto received_bytes_count = lwip_recv(client, buf.data(), buf.size() - 1, 0);
    if (received_bytes_count <= 0)
    {
        printf("[wifi] recv failed or closed: %d\n", received_bytes_count);
        return false;
    }
    buf.at(static_cast<size_t>(received_bytes_count)) = '\0';
    printf("[wifi] Received %d bytes\n", received_bytes_count);

    const auto request        = std::string_view(buf.data(), static_cast<size_t>(received_bytes_count));
    const auto first_line_end = request.find("\r\n");
    if (first_line_end == std::string_view::npos)
    {
        return false;
    }

    const auto first_line = request.substr(0, first_line_end);
    const auto method_end = first_line.find(' ');
    const auto path_end =
        (method_end != std::string_view::npos) ? first_line.find(' ', method_end + 1) : std::string_view::npos;
    if ((method_end == std::string_view::npos) or (path_end == std::string_view::npos))
    {
        return false;
    }

    const auto method = first_line.substr(0, method_end);
    const auto path   = first_line.substr(method_end + 1, path_end - method_end - 1);

    printf("[wifi] Method: %.*s, Path: %.*s\n", method.length(), method.data(), path.length(), path.data());

    if (method == "GET")
    {
        if (path == "/")
        {
            send_response(client, kProvisionPageHtml);
        }
        else if (path == "/api/config")
        {
            send_response(client, config_to_json(config), "application/json");
        }
        else if (path == "/api/sensors")
        {
            send_response(client, sensors_to_json(sm), "application/json");
        }
        else
        {
            send_response(client, "Not Found", "text/plain");
        }
    }
    else if (method == "POST")
    {
        if (path == "/api/config")
        {
            const auto body_pos = request.find("\r\n\r\n");
            if (body_pos != std::string_view::npos)
            {
                const auto body = request.substr(body_pos + 4);
                update_config_from_json(config, body);
                FlashManager::save_config(config);
                send_response(client, R"({"status":"ok"})", "application/json");
                reboot_requested = true;
            }
        }
    }

    return true;
}

bool run_provisioning_loop(int                  server,
                           SystemConfig&        config,
                           uint32_t             timeout_ms,
                           const volatile bool* cancel_flag,
                           SensorController&    sensor_controller)
{
    const auto start_ms         = utils::get_time_since_boot();
    bool       reboot_requested = false;

    while (true)
    {
        const auto now = utils::get_time_since_boot();
        if ((timeout_ms > 0U) and (now - start_ms >= timeout_ms)) [[unlikely]]
        {
            printf("[wifi] ap timeout reached, stopping provisioning\n");
            break;
        }
        if ((cancel_flag != nullptr) and (*cancel_flag))
        {
            printf("[wifi] ap provisioning cancelled\n");
            break;
        }

        fd_set read_set;
        FD_ZERO(&read_set);
        FD_SET(server, &read_set);
        timeval tv{};
        tv.tv_sec  = 0;
        tv.tv_usec = 100'000;

        const auto sel = lwip_select(server + 1, &read_set, nullptr, nullptr, &tv);
        if (sel <= 0)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (not FD_ISSET(server, &read_set))
        {
            continue;
        }

        const auto client = lwip_accept(server, nullptr, nullptr);
        if (client < 0)
        {
            printf("[wifi] Accept failed: %d\n", client);
            continue;
        }
        printf("[wifi] Client connected (sock=%d)\n", client);

        const auto timeout = timeval{
            .tv_sec  = 3,
            .tv_usec = 0,
        };
        lwip_setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        lwip_setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

        handle_client_request(client, config, reboot_requested, sensor_controller);

        if (reboot_requested)
        {
            vTaskDelay(pdMS_TO_TICKS(500));
            lwip_close(client);
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        lwip_close(client);
    }
    return reboot_requested;
}

}  // namespace

bool ConnectionController::init()
{
    if (initialized_)
    {
        return true;
    }

    if (not wifi_driver_.init()) [[unlikely]]
    {
        return false;
    }

    wifi_driver_.set_hostname(config::wifi::kHostname);
    initialized_ = true;
    return true;
}

bool ConnectionController::connect_sta(const WifiCredentials& creds)
{
    if (not creds.valid) [[unlikely]]
    {
        connected_ = false;
        return false;
    }

    if (not init()) [[unlikely]]
    {
        connected_ = false;
        return false;
    }

    provisioning_ = false;

    constexpr uint8_t max_retries = 3;
    for (uint8_t i = 0; i < max_retries; ++i)
    {
        if (wifi_driver_.connect_sta(creds.ssid.data(), creds.pass.data(), kWifiConnectTimeoutMs))
        {
            connected_ = true;
            return true;
        }

        if (i < max_retries - 1)
        {
            printf("[ConnectionController] Retrying connection in 2s... (%d/%d)\n", i + 1, max_retries);
            vTaskDelay(pdMS_TO_TICKS(1'000));
        }
    }

    connected_ = false;
    return false;
}

bool ConnectionController::start_ap_and_serve(const uint32_t             timeout_ms,
                                              SensorController&          sensor_controller,
                                              const volatile bool* const cancel_flag)
{
    if (not init())
    {
        provisioning_ = false;
        return false;
    }

    provisioning_ = true;
    connected_    = false;

    auto config = SystemConfig{};
    if (not FlashManager::load_config(config))
    {
        config                         = {};
        config.sensor_read_interval_ms = config::kDefaultSensorReadIntervalMs;
        config.irrigation_mode         = config::kDefaultIrrigationMode;
        std::strncpy(config.ap.ssid.data(), config::ap::kDefaultSsid, config.ap.ssid.size() - 1);
        std::strncpy(config.ap.pass.data(), config::ap::kDefaultPass, config.ap.pass.size() - 1);
        std::strncpy(config.wifi.ssid.data(), config::wifi::kDefaultSsid, config.wifi.ssid.size() - 1);
        std::strncpy(config.wifi.pass.data(), config::wifi::kDefaultPass, config.wifi.pass.size() - 1);
        config.mqtt.broker_port         = config::mqtt::kDefaultBrokerPort;
        config.mqtt.publish_interval_ms = config::mqtt::kDefaultPublishIntervalMs;
        std::strncpy(config.mqtt.broker_host.data(),
                     config::mqtt::kDefaultBrokerHost,
                     config.mqtt.broker_host.size() - 1);
        std::strncpy(config.mqtt.client_id.data(), config::mqtt::kDefaultClientId, config.mqtt.client_id.size() - 1);
        std::strncpy(config.mqtt.username.data(), config::mqtt::kDefaultUsername, config.mqtt.username.size() - 1);
        std::strncpy(config.mqtt.password.data(), config::mqtt::kDefaultPassword, config.mqtt.password.size() - 1);
        std::strncpy(config.mqtt.discovery_prefix.data(),
                     config::mqtt::kDefaultDiscoveryPrefix,
                     config.mqtt.discovery_prefix.size() - 1);
        std::strncpy(config.mqtt.base_topic.data(), config::mqtt::kDefaultBaseTopic, config.mqtt.base_topic.size() - 1);
    }

    const auto* ap_ssid = (config.ap.ssid[0] != '\0') ? config.ap.ssid.data() : config::ap::kDefaultSsid;
    const auto* ap_pass = (config.ap.pass[0] != '\0') ? config.ap.pass.data() : config::ap::kDefaultPass;

    if (not wifi_driver_.start_ap(ap_ssid, ap_pass))
    {
        provisioning_ = false;
        return false;
    }

    const auto server = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0)
    {
        printf("[wifi] Socket create failed\n");
        provisioning_ = false;
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(80);
    addr.sin_addr.s_addr = PP_HTONL(INADDR_ANY);

    const auto* bind_addr = std::bit_cast<const sockaddr*>(&addr);
    lwip_bind(server, bind_addr, sizeof(addr));
    lwip_listen(server, 2);

    const auto reboot_requested = run_provisioning_loop(server, config, timeout_ms, cancel_flag, sensor_controller);

    lwip_close(server);
    WifiDriver::stop_ap();
    provisioning_ = false;

    return reboot_requested;
}

bool ConnectionController::is_connected() const
{
    return connected_;
}

bool ConnectionController::is_provisioning() const
{
    return provisioning_;
}
