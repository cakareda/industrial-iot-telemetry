#pragma once

#include <string>

#include <mqtt/async_client.h>

#include "Sensor.h"

class NetworkClient {
public:
    NetworkClient(const std::string& brokerUrl, const std::string& clientId);

    // Serializes the reading to JSON and publishes it to the broker.
    // Returns true if the publish was acknowledged.
    bool sendReading(const Reading& reading);

private:
    mqtt::async_client client_;
    std::string topic_;

    static std::string toJson(const Reading& reading);
};
