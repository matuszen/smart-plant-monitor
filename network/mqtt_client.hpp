#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "app/controllers/irrigation_controller.hpp"
#include "app/controllers/sensor_controller.hpp"
#include "network/mqtt_transport.hpp"
#include "utils/types.hpp"

class MqttClient final
{
public:
    MqttClient(SensorController& sensor_controller, IrrigationController& irrigation_controller);
    ~MqttClient();

    MqttClient(const MqttClient&)            = delete;
    MqttClient& operator=(const MqttClient&) = delete;
    MqttClient(MqttClient&&)                 = delete;
    MqttClient& operator=(MqttClient&&)      = delete;

    bool init(const MqttConfig& config);
    void loop(uint32_t now_ms);
    void publish_sensor_state(uint32_t now_ms, const SensorData& data, bool watering, bool force = false);
    void publish_activity(std::string_view message);

    void     set_publish_interval(uint32_t interval_ms);
    uint32_t get_publish_interval() const;

    IrrigationController* get_irrigation_controller() const;

    SensorController* get_sensor_controller() const;

    bool is_connected() const;

    void set_wifi_ready(bool ready);

    void request_update();
    bool is_update_requested() const;
    void clear_update_request();

private:
    void ensure_mqtt(uint32_t now_ms);
    void publish_discovery();
    void publish_availability(bool online);
    void publish_sensor_discovery(std::string_view component,
                                  std::string_view object_id,
                                  std::string_view name,
                                  std::string_view value_template,
                                  std::string_view unit,
                                  std::string_view device_class = {});
    void publish_select_discovery();
    void publish_button_discovery();
    void publish_number_discovery();
    void publish_text_discovery();
    void publish_interval_state();
    void publish_update_trigger_discovery();

    void connect_mqtt();
    void subscribe_to_commands();
    void handle_command(std::string_view topic, std::string_view payload);
    void handle_mode_command(std::string_view payload);
    void handle_trigger_command(std::string_view payload);
    void handle_interval_command(std::string_view payload);

    MqttTransport transport_;
    MqttConfig    config_;

    SensorController&     sensor_controller_;
    IrrigationController& irrigation_controller_;

    SensorData last_data_ = {};

    bool wifi_ready_            = false;
    bool update_request_        = false;
    bool needs_discovery_       = true;
    bool needs_initial_publish_ = true;
    bool has_data_              = false;

    uint32_t last_publish_           = 0;
    uint32_t last_reconnect_attempt_ = 0;

    std::array<char, 128> availability_topic_     = {};
    std::array<char, 128> state_topic_            = {};
    std::array<char, 128> command_topic_          = {};
    std::array<char, 128> mode_command_topic_     = {};
    std::array<char, 128> mode_state_topic_       = {};
    std::array<char, 128> trigger_command_topic_  = {};
    std::array<char, 128> update_command_topic_   = {};
    std::array<char, 128> interval_command_topic_ = {};
    std::array<char, 128> interval_state_topic_   = {};
    std::array<char, 128> activity_state_topic_   = {};
};
