#pragma once

#include <string>

#include "Sensor.h"

class NetworkClient {
public:
    explicit NetworkClient(std::string gatewayUrl);

    // Serializes the reading to JSON and POSTs it to the gateway.
    // Returns true if the server responded with a 2xx status code.
    bool sendReading(const Reading& reading);

private:
    std::string gatewayUrl_;

    static std::string toJson(const Reading& reading);
};
