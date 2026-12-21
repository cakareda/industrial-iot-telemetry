#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Network.h"
#include "Sensor.h"
#include "hal/SimulatedSensorDriver.h"

namespace {
// Physical ranges of the simulated sensors.
constexpr double kTempMin = 18.0;
constexpr double kTempMax = 95.0;
constexpr double kPressureMin = 0.8;
constexpr double kPressureMax = 12.5;

std::atomic<bool> g_running{true};

void handleSignal(int) {
    g_running = false;
}

std::string brokerUrlFromEnv() {
    const char* env = std::getenv("MQTT_BROKER_URL");
    return env ? std::string(env) : std::string("tcp://localhost:1883");
}

// SENSOR_FAULT_RATE=0.2 makes 20% of the simulated reads fail (default: 0).
double faultRateFromEnv() {
    const char* env = std::getenv("SENSOR_FAULT_RATE");
    if (env == nullptr) {
        return 0.0;
    }
    try {
        return std::clamp(std::stod(env), 0.0, 1.0);
    } catch (const std::exception&) {
        std::cerr << "Ignoring invalid SENSOR_FAULT_RATE: " << env << std::endl;
        return 0.0;
    }
}

// The only place that knows which driver each sensor uses.
// Swapping in a real driver later means changing only this function.
Sensor makeSensor(const std::string& id, SensorType type, double faultRate) {
    const bool isTemp = type == SensorType::Temperature;
    auto driver = std::make_unique<SimulatedSensorDriver>(isTemp ? kTempMin : kPressureMin,
                                                          isTemp ? kTempMax : kPressureMax,
                                                          faultRate);
    return Sensor(id, type, std::move(driver));
}

void sensorLoop(Sensor sensor, const std::string& brokerUrl) {
    if (!sensor.init()) {
        std::cerr << "Sensor " << sensor.id() << ": init failed" << std::endl;
        return;
    }

    NetworkClient client(brokerUrl, "sensor-node-" + sensor.id());
    while (g_running) {
        if (const auto reading = sensor.read()) {
            client.sendReading(*reading);
        } else {
            // "+" prints the uint8_t as a number instead of as a character.
            std::cerr << "Sensor " << sensor.id() << ": read failed, status register=0x"
                      << std::hex << +sensor.driverStatus() << std::dec << std::endl;
        }
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
}
}  // namespace

int main() {
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    const std::string brokerUrl = brokerUrlFromEnv();
    const double faultRate = faultRateFromEnv();
    std::cout << "Sensor node starting, publishing to " << brokerUrl
              << " (simulated fault rate " << faultRate << ")" << std::endl;

    std::vector<Sensor> sensors;
    sensors.push_back(makeSensor("temp-01", SensorType::Temperature, faultRate));
    sensors.push_back(makeSensor("temp-02", SensorType::Temperature, faultRate));
    sensors.push_back(makeSensor("pressure-01", SensorType::Pressure, faultRate));

    std::vector<std::thread> threads;
    threads.reserve(sensors.size());
    for (auto& sensor : sensors) {
        // A Sensor owns a unique_ptr, so it cannot be copied: it is moved into its thread.
        threads.emplace_back(sensorLoop, std::move(sensor), std::cref(brokerUrl));
    }

    for (auto& t : threads) {
        t.join();
    }

    std::cout << "Sensor node stopped." << std::endl;
    return 0;
}
