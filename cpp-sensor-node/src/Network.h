#pragma once

#include <chrono>
#include <string>

#include <mqtt/async_client.h>

#include "Sensor.h"

class NetworkClient {
public:
    NetworkClient(const std::string& brokerUrl, const std::string& clientId);

    // Serializes the reading to JSON and publishes it to the broker.
    // Reconnects first if the connection was lost.
    // Returns true only if the broker acknowledged the message (QoS 1 PUBACK).
    bool sendReading(const Reading& reading);

private:
    using Clock = std::chrono::steady_clock;

    mqtt::async_client client_;
    mqtt::connect_options connOpts_;
    std::string topic_;

    // Reconnection with exponential backoff: 1 s, 2 s, 4 s ... up to 30 s
    // between attempts, so that many devices don't hammer a broker that is down.
    bool wasConnected_ = false;
    std::chrono::seconds retryDelay_;
    Clock::time_point nextConnectAttempt_{};

    // Returns true if connected (connecting first if needed and allowed).
    bool ensureConnected();

    static std::string toJson(const Reading& reading);
};
