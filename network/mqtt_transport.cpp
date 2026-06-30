#include "network/mqtt_transport.hpp"

#include <lwip/apps/mqtt.h>
#include <lwip/dns.h>
#include <lwip/err.h>
#include <lwip/ip4_addr.h>
#include <lwip/ip_addr.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

MqttTransport::~MqttTransport()
{
    disconnect();
    if (client_ != nullptr)
    {
        mqtt_client_free(client_);
        client_ = nullptr;
    }
}

bool MqttTransport::init(const char* const client_id,
                         const char* const host,
                         const uint16_t    port,
                         const char* const user,
                         const char* const pass)
{
    client_id_ = client_id;
    host_      = host;
    port_      = port;
    user_      = user;
    pass_      = pass;

    if (client_ == nullptr)
    {
        client_ = mqtt_client_new();
    }

    return client_ != nullptr;
}

void MqttTransport::connect(ConnectCallback cb)
{
    if (client_ == nullptr)
    {
        if (cb)
        {
            cb(false);
        }
        return;
    }

    if (connected_)
    {
        if (cb)
        {
            cb(true);
        }
        return;
    }

    connect_cb_ = std::move(cb);

    ip_addr_t  target_addr;
    const auto err = dns_gethostbyname(
        host_.c_str(),
        &target_addr,
        [](const char* name, const ip_addr_t* ipaddr, void* callback_arg) -> void {
            auto* self = static_cast<MqttTransport*>(callback_arg);
            if (ipaddr == nullptr)
            {
                printf("[MqttTransport] DNS resolution failed for %s\n", name);
                if (self->connect_cb_)
                {
                    self->connect_cb_(false);
                }
                return;
            }

            mqtt_connect_client_info_t ci{};
            ci.client_id   = self->client_id_.c_str();
            ci.client_user = self->user_.empty() ? nullptr : self->user_.c_str();
            ci.client_pass = self->pass_.empty() ? nullptr : self->pass_.c_str();
            ci.keep_alive  = 60;
            ci.will_topic  = nullptr;
            ci.will_msg    = nullptr;
            ci.will_qos    = 0;
            ci.will_retain = 0;

            mqtt_client_connect(self->client_, ipaddr, self->port_, &MqttTransport::mqtt_connection_cb, self, &ci);
        },
        this);

    if (err == ERR_OK)
    {
        mqtt_connect_client_info_t ci{};
        ci.client_id   = client_id_.c_str();
        ci.client_user = user_.empty() ? nullptr : user_.c_str();
        ci.client_pass = pass_.empty() ? nullptr : pass_.c_str();
        ci.keep_alive  = 60;

        mqtt_client_connect(client_, &target_addr, port_, &MqttTransport::mqtt_connection_cb, this, &ci);
    }
    else if (err != ERR_INPROGRESS)
    {
        printf("[MqttTransport] DNS request failed: %d\n", err);
        if (connect_cb_)
        {
            connect_cb_(false);
        }
    }
}

void MqttTransport::disconnect()
{
    if (client_ != nullptr and connected_)
    {
        mqtt_disconnect(client_);
    }
    connected_ = false;
}

bool MqttTransport::publish(const char* const topic, const char* const payload, const bool retain)
{
    if (not connected_ or client_ == nullptr)
    {
        return false;
    }

    const auto err = mqtt_publish(client_,
                                  topic,
                                  payload,
                                  static_cast<uint16_t>(std::strlen(payload)),
                                  0,
                                  retain ? 1 : 0,
                                  nullptr,
                                  nullptr);
    return err == ERR_OK;
}

bool MqttTransport::subscribe(const char* const topic)
{
    if (not connected_ or client_ == nullptr)
    {
        return false;
    }

    const auto err = mqtt_sub_unsub(client_, topic, 0, nullptr, nullptr, 1);
    return err == ERR_OK;
}

void MqttTransport::set_on_message(MessageCallback cb)
{
    message_cb_ = std::move(cb);
    if (client_ != nullptr)
    {
        mqtt_set_inpub_callback(client_,
                                &MqttTransport::mqtt_incoming_publish_cb,
                                &MqttTransport::mqtt_incoming_data_cb,
                                this);
    }
}

bool MqttTransport::is_connected() const
{
    return connected_;
}

void MqttTransport::mqtt_connection_cb(mqtt_client_t* const           client,
                                       void* const                    arg,
                                       const mqtt_connection_status_t status)
{
    auto* self = static_cast<MqttTransport*>(arg);
    if (status == MQTT_CONNECT_ACCEPTED)
    {
        printf("[MqttTransport] Connected\n");
        self->connected_ = true;
        if (self->connect_cb_)
        {
            self->connect_cb_(true);
        }

        if (self->message_cb_)
        {
            mqtt_set_inpub_callback(client,
                                    &MqttTransport::mqtt_incoming_publish_cb,
                                    &MqttTransport::mqtt_incoming_data_cb,
                                    self);
        }
    }
    else
    {
        printf("[MqttTransport] Connection failed: %d\n", status);
        self->connected_ = false;
        if (self->connect_cb_)
        {
            self->connect_cb_(false);
        }
    }
}

void MqttTransport::mqtt_incoming_publish_cb(void* const arg, const char* const topic, const uint32_t tot_len)
{
    auto* self            = static_cast<MqttTransport*>(arg);
    self->incoming_topic_ = topic;
    self->incoming_payload_.clear();
    self->incoming_payload_.reserve(tot_len);
}

void MqttTransport::mqtt_incoming_data_cb(void* const          arg,
                                          const uint8_t* const data,
                                          const uint16_t       len,
                                          const uint8_t        flags)
{
    auto* self = static_cast<MqttTransport*>(arg);
    for (uint16_t i = 0; i < len; ++i)
    {
        self->incoming_payload_.push_back(static_cast<char>(data[i]));
    }

    if (flags & MQTT_DATA_FLAG_LAST)
    {
        if (self->message_cb_)
        {
            self->message_cb_(self->incoming_topic_, self->incoming_payload_);
        }
    }
}
