#include "Network.h"

#include <algorithm>
#include <sstream>

#include "Log.h"

namespace {
constexpr int kQos = 1;
constexpr std::chrono::seconds kTimeout{5};
constexpr std::chrono::seconds kMinRetryDelay{1};
constexpr std::chrono::seconds kMaxRetryDelay{30};
}  // namespace

NetworkClient::NetworkClient(const std::string& brokerUrl, const std::string& clientId)
    : client_(brokerUrl, clientId), topic_("telemetry/readings"), retryDelay_(kMinRetryDelay) {
    connOpts_.set_clean_session(true);
    connOpts_.set_connect_timeout(kTimeout);
    ensureConnected();  // first attempt; if it fails, sendReading() retries later
}

bool NetworkClient::ensureConnected() {
    if (client_.is_connected()) {
        return true;
    }
    if (wasConnected_) {
        logLine(std::cerr, "MQTT connection lost");
        wasConnected_ = false;
    }

    // Still waiting for the backoff delay to pass: don't try yet.
    const auto now = Clock::now();
    if (now < nextConnectAttempt_) {
        return false;
    }

    std::string error = "timed out";
    try {
        // connect() returns a token (like a Java Future); wait_for() returns
        // true only if the operation finished within the timeout.
        if (client_.connect(connOpts_)->wait_for(kTimeout)) {
            logLine(std::cout, "MQTT connected to ", client_.get_server_uri());
            wasConnected_ = true;
            retryDelay_ = kMinRetryDelay;
            return true;
        }
    } catch (const mqtt::exception& e) {
        error = e.what();
    }
    logLine(std::cerr, "MQTT connect failed (", error, "), next attempt in ",
            retryDelay_.count(), " s");

    nextConnectAttempt_ = now + retryDelay_;
    retryDelay_ = std::min(retryDelay_ * 2, kMaxRetryDelay);
    return false;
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
    if (!ensureConnected()) {
        logLine(std::cerr, "MQTT client not connected, dropping reading");
        return false;
    }

    const std::string payload = toJson(reading);

    try {
        auto msg = mqtt::make_message(topic_, payload);
        msg->set_qos(kQos);
        // With QoS 1 the token completes when the broker's PUBACK arrives.
        // Before this fix the result of wait_for() was ignored, so a timeout
        // was reported as success.
        if (!client_.publish(msg)->wait_for(kTimeout)) {
            logLine(std::cerr, "MQTT publish not acknowledged within ", kTimeout.count(), " s");
            return false;
        }
        return true;
    } catch (const mqtt::exception& e) {
        logLine(std::cerr, "MQTT publish failed: ", e.what());
        return false;
    }
}
