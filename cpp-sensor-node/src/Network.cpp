#include "Network.h"

#include <chrono>
#include <iostream>
#include <sstream>

namespace {
constexpr int kQos = 1;
constexpr int kTimeoutSec = 5;
}  // namespace

NetworkClient::NetworkClient(const std::string& brokerUrl, const std::string& clientId)
    : client_(brokerUrl, clientId), topic_("telemetry/readings") {
    mqtt::connect_options connOpts;
    connOpts.set_clean_session(true);
    connOpts.set_connect_timeout(std::chrono::seconds(kTimeoutSec));

    try {
        client_.connect(connOpts)->wait();
    } catch (const mqtt::exception& e) {
        std::cerr << "MQTT connect failed: " << e.what() << std::endl;
    }
}

std::string NetworkClient::toJson(const Reading& reading) {
    std::ostringstream oss;
    oss << "{"
        << "\"sensor_id\":\"" << reading.sensorId << "\","
        << "\"sensor_type\":\"" << reading.sensorType << "\","
        << "\"value\":" << reading.value << ","
        << "\"timestamp_ms\":" << reading.timestampMs
        << "}";
    return oss.str();
}

bool NetworkClient::sendReading(const Reading& reading) {
    if (!client_.is_connected()) {
        std::cerr << "MQTT client not connected, dropping reading" << std::endl;
        return false;
    }

    const std::string payload = toJson(reading);

    try {
        auto msg = mqtt::make_message(topic_, payload);
        msg->set_qos(kQos);
        client_.publish(msg)->wait_for(std::chrono::seconds(kTimeoutSec));
        return true;
    } catch (const mqtt::exception& e) {
        std::cerr << "MQTT publish failed: " << e.what() << std::endl;
        return false;
    }
}
