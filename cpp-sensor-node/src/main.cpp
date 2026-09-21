#include <curl/curl.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

#include "Network.h"
#include "Sensor.h"

namespace {
std::atomic<bool> g_running{true};

void handleSignal(int) {
    g_running = false;
}

std::string gatewayUrlFromEnv() {
    const char* env = std::getenv("GATEWAY_URL");
    return env ? std::string(env) : std::string("http://localhost:8000/api/v1/telemetry");
}

void sensorLoop(Sensor sensor, const std::string& gatewayUrl) {
    NetworkClient client(gatewayUrl);
    while (g_running) {
        const Reading reading = sensor.generateReading();
        client.sendReading(reading);
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
}
}  // namespace

int main() {
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    curl_global_init(CURL_GLOBAL_DEFAULT);

    const std::string gatewayUrl = gatewayUrlFromEnv();
    std::cout << "Sensor node starting, posting to " << gatewayUrl << std::endl;

    std::vector<Sensor> sensors;
    sensors.emplace_back("temp-01", SensorType::Temperature);
    sensors.emplace_back("temp-02", SensorType::Temperature);
    sensors.emplace_back("pressure-01", SensorType::Pressure);

    std::vector<std::thread> threads;
    threads.reserve(sensors.size());
    for (auto& sensor : sensors) {
        threads.emplace_back(sensorLoop, sensor, std::cref(gatewayUrl));
    }

    for (auto& t : threads) {
        t.join();
    }

    curl_global_cleanup();
    std::cout << "Sensor node stopped." << std::endl;
    return 0;
}
