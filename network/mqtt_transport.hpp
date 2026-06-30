#pragma once

#include <lwip/apps/mqtt.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

class MqttTransport final
{
public:
    using ConnectCallback = std::function<void(bool success)>;
    using MessageCallback = std::function<void(std::string_view topic, std::string_view payload)>;

    MqttTransport() = default;
    ~MqttTransport();

    MqttTransport(const MqttTransport&)            = delete;
    MqttTransport& operator=(const MqttTransport&) = delete;
    MqttTransport(MqttTransport&&)                 = delete;
    MqttTransport& operator=(MqttTransport&&)      = delete;

    bool init(const char* client_id, const char* host, uint16_t port, const char* user, const char* pass);
    void connect(ConnectCallback cb);
    void disconnect();

    bool publish(const char* topic, const char* payload, bool retain = false);
    bool subscribe(const char* topic);

    void set_on_message(MessageCallback cb);
    bool is_connected() const;

private:
    static void mqtt_connection_cb(mqtt_client_t* client, void* arg, mqtt_connection_status_t status);
    static void mqtt_incoming_publish_cb(void* arg, const char* topic, uint32_t tot_len);
    static void mqtt_incoming_data_cb(void* arg, const uint8_t* data, uint16_t len, uint8_t flags);

    mqtt_client_t* client_ = nullptr;
    std::string    host_;
    uint16_t       port_ = 0;
    std::string    client_id_;
    std::string    user_;
    std::string    pass_;

    bool            connected_ = false;
    ConnectCallback connect_cb_;
    MessageCallback message_cb_;

    std::string incoming_topic_;
    std::string incoming_payload_;
};
