#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Log.h"
#include "Network.h"
#include "Sensor.h"
#include "hal/SimulatedSensorDriver.h"
#include "power/AdaptiveSampler.h"

namespace {
using Ms = std::chrono::milliseconds;

// Physical ranges of the simulated sensors.
constexpr double kTempMin = 18.0;
constexpr double kTempMax = 95.0;
constexpr double kPressureMin = 0.8;
constexpr double kPressureMax = 12.5;

// Changes smaller than this are not worth a message.
constexpr double kTempDeadband = 0.5;       // degrees C
constexpr double kPressureDeadband = 0.05;  // bar

// Fixed-rate mode, as before the energy optimisation.
constexpr Ms kFixedInterval{2000};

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
        logLine(std::cerr, "Ignoring invalid SENSOR_FAULT_RATE: ", env);
        return 0.0;
    }
}

// POWER_MODE=fixed publishes every 2 s like before; anything else is adaptive.
bool adaptiveModeFromEnv() {
    const char* env = std::getenv("POWER_MODE");
    return env == nullptr || std::string(env) != "fixed";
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

AdaptiveSampler::Config samplingConfigFor(SensorType type, bool adaptive) {
    if (!adaptive) {
        return AdaptiveSampler::fixedRate(kFixedInterval);
    }
    AdaptiveSampler::Config config{};
    config.deadband = type == SensorType::Temperature ? kTempDeadband : kPressureDeadband;
    return config;  // default intervals: 1 s .. 16 s, heartbeat every 60 s
}

Ms nowMs() {
    return std::chrono::duration_cast<Ms>(std::chrono::steady_clock::now().time_since_epoch());
}

// Sleeps in small steps, so that Ctrl+C / SIGTERM is handled quickly even
// during a long low-power interval.
void sleepFor(Ms duration) {
    const auto end = nowMs() + duration;
    while (g_running && nowMs() < end) {
        std::this_thread::sleep_for(std::min(Ms{100}, end - nowMs()));
    }
}

// "0x05" for the status register (the "+" turns the uint8_t into a number,
// otherwise it would be printed as a character).
std::string toHex(std::uint8_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::setw(2) << std::setfill('0') << +value;
    return oss.str();
}

void sensorLoop(Sensor sensor, const std::string& brokerUrl, bool adaptive) {
    if (!sensor.init()) {
        logLine(std::cerr, "Sensor ", sensor.id(), ": init failed");
        return;
    }

    AdaptiveSampler sampler(samplingConfigFor(sensor.type(), adaptive));
    NetworkClient client(brokerUrl, "sensor-node-" + sensor.id());
    long sent = 0;
    long dropped = 0;
    long readFailures = 0;

    while (g_running) {
        Ms wait = kFixedInterval;
        if (const auto reading = sensor.read()) {
            const auto decision = sampler.onSample(reading->value, nowMs());
            if (decision.publish) {
                if (client.sendReading(*reading)) {
                    ++sent;
                } else {
                    ++dropped;  // no broker connection or no acknowledgement
                }
            }
            sensor.setLowPower(decision.lowPower);
            wait = decision.nextInterval;
        } else {
            ++readFailures;
            logLine(std::cerr, "Sensor ", sensor.id(), ": read failed, status register=",
                    toHex(sensor.driverStatus()));
        }
        sleepFor(wait);
    }

    // Summary, useful to compare POWER_MODE=fixed and adaptive.
    logLine(std::cout, "Sensor ", sensor.id(), ": ", sampler.stats().samples, " samples, ",
            sent, " sent, ", dropped, " dropped, ", readFailures, " read failures");
}
}  // namespace

int main() {
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    const std::string brokerUrl = brokerUrlFromEnv();
    const double faultRate = faultRateFromEnv();
    const bool adaptive = adaptiveModeFromEnv();
    logLine(std::cout, "Sensor node starting, publishing to ", brokerUrl, " (power mode ",
            adaptive ? "adaptive" : "fixed", ", simulated fault rate ", faultRate, ")");

    std::vector<Sensor> sensors;
    sensors.push_back(makeSensor("temp-01", SensorType::Temperature, faultRate));
    sensors.push_back(makeSensor("temp-02", SensorType::Temperature, faultRate));
    sensors.push_back(makeSensor("pressure-01", SensorType::Pressure, faultRate));

    std::vector<std::thread> threads;
    threads.reserve(sensors.size());
    for (auto& sensor : sensors) {
        // A Sensor owns a unique_ptr, so it cannot be copied: it is moved into its thread.
        threads.emplace_back(sensorLoop, std::move(sensor), std::cref(brokerUrl), adaptive);
    }

    for (auto& t : threads) {
        t.join();
    }

    logLine(std::cout, "Sensor node stopped.");
    return 0;
}
