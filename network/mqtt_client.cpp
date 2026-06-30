#include "network/mqtt_client.hpp"

#include <pico/time.h>

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "config/config.hpp"
#include "utils/types.hpp"

namespace
{

constexpr bool has_value(const char* const text)
{
    return (text != nullptr) and (std::char_traits<char>::length(text) > 0);
}

template <typename... Args>
void format_topic(std::span<char> buffer, const char* fmt, Args... args)
{
    (void)std::snprintf(buffer.data(), buffer.size(), fmt, args...);
}

template <size_t N>
void build_discovery_json(std::array<char, N>& payload,
                          const char*          name,
                          const char*          unique_id,
                          const char*          cmd_topic,
                          const char*          state_topic,
                          const char*          availability_topic,
                          const char*          device_class   = nullptr,
                          const char*          unit           = nullptr,
                          const char*          value_template = nullptr,
                          const char*          options        = nullptr,
                          const char*          min            = nullptr,
                          const char*          max            = nullptr)
{
    int        offset = 0;
    const auto append = [&](const char* fmt, auto... args) -> void {
        if (offset < 0)
        {
            return;
        }
        const auto remaining = std::span(payload).subspan(offset);
        const auto written   = std::snprintf(remaining.data(), remaining.size(), fmt, args...);
        if (written < 0 or static_cast<size_t>(written) >= remaining.size())
        {
            offset = -1;
        }
        else
        {
            offset += written;
        }
    };

    append(R"({"name":"%s","uniq_id":"%s","avty_t":"%s")", name, unique_id, availability_topic);

    if (cmd_topic)
    {
        append(R"(,"cmd_t":"%s")", cmd_topic);
    }
    if (state_topic)
    {
        append(R"(,"stat_t":"%s")", state_topic);
    }
    if (device_class)
    {
        append(R"(,"dev_cla":"%s")", device_class);
    }
    if (unit)
    {
        append(R"(,"unit_of_meas":"%s")", unit);
    }
    if (value_template)
    {
        append(R"(,"val_tpl":"%s")", value_template);
    }
    if (options)
    {
        append(R"(,"options":%s)", options);
    }
    if (min)
    {
        append(R"(,"min":%s)", min);
    }
    if (max)
    {
        append(R"(,"max":%s)", max);
    }

    append(R"(,"device":{"ids":["%s"],"name":"%.*s"}})",
           config::system::kIdentifier,
           static_cast<int>(config::system::kName.size()),
           config::system::kName.data());
}

}  // namespace

MqttClient::MqttClient(SensorController& sensor_controller, IrrigationController& irrigation_controller)
    : sensor_controller_(sensor_controller), irrigation_controller_(irrigation_controller)
{}

MqttClient::~MqttClient() = default;

uint32_t MqttClient::get_publish_interval() const
{
    return config_.publish_interval_ms;
}

IrrigationController* MqttClient::get_irrigation_controller() const
{
    return &irrigation_controller_;
}

SensorController* MqttClient::get_sensor_controller() const
{
    return &sensor_controller_;
}

bool MqttClient::is_connected() const
{
    return transport_.is_connected();
}

void MqttClient::set_wifi_ready(bool ready)
{
    wifi_ready_ = ready;
}

void MqttClient::request_update()
{
    update_request_ = true;
}

bool MqttClient::is_update_requested() const
{
    return update_request_;
}

void MqttClient::clear_update_request()
{
    update_request_ = false;
}

bool MqttClient::init(const MqttConfig& config)
{
    config_ = config;
    if (not config_.enabled)
    {
        return true;
    }

    const auto* base = config_.base_topic.data();
    format_topic(availability_topic_, "%s/availability", base);
    format_topic(state_topic_, "%s/state", base);
    format_topic(command_topic_, "%s/command", base);
    format_topic(mode_command_topic_, "%s/mode/set", base);
    format_topic(mode_state_topic_, "%s/mode/state", base);
    format_topic(trigger_command_topic_, "%s/trigger/set", base);
    format_topic(update_command_topic_, "%s/update/trigger", base);
    format_topic(interval_command_topic_, "%s/interval/set", base);
    format_topic(interval_state_topic_, "%s/interval/state", base);
    format_topic(activity_state_topic_, "%s/activity/state", base);

    printf("[MQTTClient] Initializing MQTT integration...\n");

    if (not transport_.init(config_.client_id.data(),
                            config_.broker_host.data(),
                            config_.broker_port,
                            config_.username.data(),
                            config_.password.data()))
    {
        printf("[MQTTClient] ERROR: Transport init failed\n");
        return false;
    }

    transport_.set_on_message(
        [this](std::string_view topic, std::string_view payload) -> void { this->handle_command(topic, payload); });

    printf("[MQTTClient] MQTT client ready\n");
    return true;
}

void MqttClient::loop(const uint32_t now_ms)
{
    if (not config_.enabled)
    {
        return;
    }

    ensure_mqtt(now_ms);

    if (is_connected())
    {
        if (needs_discovery_)
        {
            publish_discovery();
            needs_discovery_ = false;
        }
        if (needs_initial_publish_)
        {
            if (has_data_)
            {
                publish_sensor_state(now_ms, last_data_, irrigation_controller_.is_watering(), true);
            }
            publish_interval_state();
            needs_initial_publish_ = false;
        }
    }
}

void MqttClient::ensure_mqtt(const uint32_t now_ms)
{
    if (not wifi_ready_)
    {
        return;
    }

    if (transport_.is_connected())
    {
        return;
    }

    if ((now_ms - last_reconnect_attempt_) < config::mqtt::kReconnectIntervalMs)
    {
        return;
    }

    last_reconnect_attempt_ = now_ms;
    connect_mqtt();
}

void MqttClient::connect_mqtt()
{
    printf("[MQTTClient] Connecting to MQTT broker...\n");
    transport_.connect([this](const bool success) -> void {
        if (success)
        {
            printf("[MQTTClient] Connected callback\n");
            publish_availability(true);
            subscribe_to_commands();
            needs_discovery_       = true;
            needs_initial_publish_ = true;
        }
        else
        {
            printf("[MQTTClient] Connection failed callback\n");
        }
    });
}

void MqttClient::publish_sensor_state(const uint32_t    now_ms,
                                      const SensorData& data,
                                      const bool        watering,
                                      const bool        force)
{
    if (not config_.enabled)
    {
        return;
    }

    last_data_ = data;
    has_data_  = true;

    if (not is_connected())
    {
        return;
    }

    if (not force and (now_ms - last_publish_) < config_.publish_interval_ms)
    {
        return;
    }

    std::array<char, 256> payload{};

    const auto is_light_data_valid = data.light.is_valid();
    const auto is_water_data_valid = data.water.is_valid();

    (void)std::snprintf(payload.data(),
                        payload.size(),
                        "{\"temperature\":%.2f,\"humidity\":%.2f,\"pressure\":%.2f,"
                        "\"soil_moisture\":%.2f,\"light_lux\":%.2f,\"light_available\":%s,"
                        "\"water_level\":%.2f,\"water_level_available\":%s,\"watering\":%s}",
                        data.environment.temperature,
                        data.environment.humidity,
                        data.environment.pressure,
                        data.soil.percentage,
                        is_light_data_valid ? data.light.lux : 0.0F,
                        is_light_data_valid ? "true" : "false",
                        is_water_data_valid ? data.water.percentage : 0.0F,
                        is_water_data_valid ? "true" : "false",
                        watering ? "true" : "false");

    if (transport_.publish(state_topic_.data(), payload.data()))
    {
        last_publish_ = now_ms;
    }
}

void MqttClient::publish_discovery()
{
    publish_sensor_discovery("sensor",
                             "temperature",
                             "Temperature",
                             "{{ value_json.temperature }}",
                             "°C",
                             "temperature");
    sleep_ms(50);
    publish_sensor_discovery("sensor", "humidity", "Humidity", "{{ value_json.humidity }}", "%", "humidity");
    sleep_ms(50);
    publish_sensor_discovery("sensor", "pressure", "Air Pressure", "{{ value_json.pressure }}", "hPa", "pressure");
    sleep_ms(50);
    publish_sensor_discovery("sensor", "soil", "Soil Moisture", "{{ value_json.soil_moisture }}", "%", "moisture");
    sleep_ms(50);
    publish_sensor_discovery("sensor", "light", "Ambient Light", "{{ value_json.light_lux }}", "lx", "illuminance");
    sleep_ms(50);
    publish_sensor_discovery("sensor", "water", "Water Level", "{{ value_json.water_level }}", "%");
    sleep_ms(50);
    publish_select_discovery();
    sleep_ms(50);
    publish_button_discovery();
    sleep_ms(50);
    publish_update_trigger_discovery();
    sleep_ms(50);
    publish_number_discovery();
    sleep_ms(50);
    publish_text_discovery();
}

void MqttClient::publish_availability(const bool online)
{
    (void)transport_.publish(availability_topic_.data(), online ? "online" : "offline", true);
}

void MqttClient::publish_sensor_discovery(const std::string_view component,
                                          const std::string_view object_id,
                                          const std::string_view name,
                                          const std::string_view value_template,
                                          const std::string_view unit,
                                          const std::string_view device_class)
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/%.*s/%.*s/config",
                        config_.discovery_prefix.data(),
                        static_cast<int32_t>(component.size()),
                        component.data(),
                        static_cast<int32_t>(object_id.size()),
                        object_id.data());

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(),
                        unique_id.size(),
                        "%s_%.*s",
                        config::system::kIdentifier,
                        static_cast<int32_t>(object_id.size()),
                        object_id.data());

    build_discovery_json(payload,
                         std::string(name).c_str(),
                         unique_id.data(),
                         nullptr,
                         state_topic_.data(),
                         availability_topic_.data(),
                         device_class.empty() ? nullptr : std::string(device_class).c_str(),
                         unit.empty() ? nullptr : std::string(unit).c_str(),
                         std::string(value_template).c_str());

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_select_discovery()
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/select/%s_mode/config",
                        config_.discovery_prefix.data(),
                        config::system::kIdentifier);

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(), unique_id.size(), "%s_mode", config::system::kIdentifier);

    build_discovery_json(payload,
                         "Irrigation Mode",
                         unique_id.data(),
                         mode_command_topic_.data(),
                         mode_state_topic_.data(),
                         availability_topic_.data(),
                         nullptr,
                         nullptr,
                         nullptr,
                         R"(["OFF","MANUAL","TIMER","HUMIDITY","EVAPOTRANSPIRATION"])");

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_button_discovery()
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/button/%s_trigger/config",
                        config_.discovery_prefix.data(),
                        config::system::kIdentifier);

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(), unique_id.size(), "%s_trigger", config::system::kIdentifier);

    build_discovery_json(payload,
                         "Trigger Irrigation",
                         unique_id.data(),
                         trigger_command_topic_.data(),
                         nullptr,
                         availability_topic_.data());

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_update_trigger_discovery()
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/button/%s_update/config",
                        config_.discovery_prefix.data(),
                        config::system::kIdentifier);

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(), unique_id.size(), "%s_update", config::system::kIdentifier);

    build_discovery_json(payload,
                         "Update Sensors",
                         unique_id.data(),
                         update_command_topic_.data(),
                         nullptr,
                         availability_topic_.data());

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_number_discovery()
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/number/%s_interval/config",
                        config_.discovery_prefix.data(),
                        config::system::kIdentifier);

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(), unique_id.size(), "%s_interval", config::system::kIdentifier);

    build_discovery_json(payload,
                         "Update Interval",
                         unique_id.data(),
                         interval_command_topic_.data(),
                         interval_state_topic_.data(),
                         availability_topic_.data(),
                         nullptr,
                         "s",
                         nullptr,
                         nullptr,
                         "60",
                         "86400");

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_text_discovery()
{
    std::array<char, 128> topic{};
    (void)std::snprintf(topic.data(),
                        topic.size(),
                        "%s/text/%s_activity/config",
                        config_.discovery_prefix.data(),
                        config::system::kIdentifier);

    std::array<char, 512> payload{};
    std::array<char, 64>  unique_id{};
    (void)std::snprintf(unique_id.data(), unique_id.size(), "%s_activity", config::system::kIdentifier);

    build_discovery_json(payload,
                         "Activity Log",
                         unique_id.data(),
                         nullptr,
                         activity_state_topic_.data(),
                         availability_topic_.data());

    (void)transport_.publish(topic.data(), payload.data(), true);
}

void MqttClient::publish_interval_state()
{
    std::array<char, 16> payload{};
    (void)std::snprintf(payload.data(), payload.size(), "%u", config_.publish_interval_ms / 1000);
    (void)transport_.publish(interval_state_topic_.data(), payload.data(), true);
}

void MqttClient::subscribe_to_commands()
{
    (void)transport_.subscribe(mode_command_topic_.data());
    (void)transport_.subscribe(trigger_command_topic_.data());
    (void)transport_.subscribe(update_command_topic_.data());
    (void)transport_.subscribe(interval_command_topic_.data());
}

void MqttClient::handle_command(const std::string_view topic, const std::string_view payload)
{
    if (payload.empty())
    {
        return;
    }

    printf("[MQTTClient] Command received on %.*s: %.*s\n",
           static_cast<int>(topic.size()),
           topic.data(),
           static_cast<int>(payload.size()),
           payload.data());

    if (topic == std::string_view(mode_command_topic_.data()))
    {
        handle_mode_command(payload);
    }
    else if (topic == std::string_view(trigger_command_topic_.data()))
    {
        handle_trigger_command(payload);
    }
    else if (topic == std::string_view(update_command_topic_.data()))
    {
        if (payload == "PRESS")
        {
            request_update();
        }
    }
    else if (topic == std::string_view(interval_command_topic_.data()))
    {
        handle_interval_command(payload);
    }
}

void MqttClient::handle_mode_command(const std::string_view payload)
{
    auto mode = IrrigationMode::Off;
    if (payload == "OFF")
    {
        mode = IrrigationMode::Off;
    }
    else if (payload == "MANUAL")
    {
        mode = IrrigationMode::Manual;
    }
    else if (payload == "TIMER")
    {
        mode = IrrigationMode::Timer;
    }
    else if (payload == "HUMIDITY")
    {
        mode = IrrigationMode::Humidity;
    }
    else if (payload == "EVAPOTRANSPIRATION")
    {
        mode = IrrigationMode::Evapotranspiration;
    }
    else
    {
        return;
    }

    irrigation_controller_.set_mode(mode);
    (void)transport_.publish(mode_state_topic_.data(), std::string(payload).c_str(), true);
}

void MqttClient::handle_trigger_command(const std::string_view payload)
{
    if (payload == "PRESS" and irrigation_controller_.get_mode() == IrrigationMode::Manual)
    {
        const auto water_level = sensor_controller_.read_water_level();
        if (water_level.is_empty())
        {
            printf("[MQTTClient] Trigger ignored: Water tank is empty\n");
            publish_activity("Trigger ignored: Empty tank");
            return;
        }
        irrigation_controller_.start_watering(config::kDefaultWateringDurationMs);
    }
}

void MqttClient::handle_interval_command(const std::string_view payload)
{
    uint32_t interval_sec = 0;
    const auto [_, ec]    = std::from_chars(payload.begin(), payload.end(), interval_sec);
    if (ec == std::errc() and interval_sec >= 60 and interval_sec <= 86400)
    {
        set_publish_interval(interval_sec * 1000);
    }
}

void MqttClient::set_publish_interval(const uint32_t interval_ms)
{
    config_.publish_interval_ms = interval_ms;
    publish_interval_state();
}

void MqttClient::publish_activity(const std::string_view message)
{
    (void)transport_.publish(activity_state_topic_.data(), std::string(message).c_str(), true);
}
