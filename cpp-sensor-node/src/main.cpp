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

std::string brokerUrlFromEnv() {
    const char* env = std::getenv("MQTT_BROKER_URL");
    return env ? std::string(env) : std::string("tcp://localhost:1883");
}

void sensorLoop(Sensor sensor, const std::string& brokerUrl) {
    NetworkClient client(brokerUrl, "sensor-node-" + sensor.id());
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

    const std::string brokerUrl = brokerUrlFromEnv();
    std::cout << "Sensor node starting, publishing to " << brokerUrl << std::endl;

    std::vector<Sensor> sensors;
    sensors.emplace_back("temp-01", SensorType::Temperature);
    sensors.emplace_back("temp-02", SensorType::Temperature);
    sensors.emplace_back("pressure-01", SensorType::Pressure);

    std::vector<std::thread> threads;
    threads.reserve(sensors.size());
    for (auto& sensor : sensors) {
        threads.emplace_back(sensorLoop, sensor, std::cref(brokerUrl));
    }

    for (auto& t : threads) {
        t.join();
    }

    std::cout << "Sensor node stopped." << std::endl;
    return 0;
}
