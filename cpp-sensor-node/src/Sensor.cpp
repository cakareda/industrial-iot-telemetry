#include "Sensor.h"

#include <chrono>

namespace {
constexpr double kTempMin = 18.0;
constexpr double kTempMax = 95.0;
constexpr double kPressureMin = 0.8;
constexpr double kPressureMax = 12.5;

long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
}  // namespace

Sensor::Sensor(std::string id, SensorType type)
    : id_(std::move(id)),
      type_(type),
      rng_(std::random_device{}()),
      dist_(type == SensorType::Temperature ? kTempMin : kPressureMin,
            type == SensorType::Temperature ? kTempMax : kPressureMax) {}

Reading Sensor::generateReading() {
    return Reading{id_, typeToString(type_), dist_(rng_), nowMs()};
}

std::string Sensor::typeToString(SensorType type) {
    switch (type) {
        case SensorType::Temperature:
            return "temperature";
        case SensorType::Pressure:
            return "pressure";
    }
    return "unknown";
}
