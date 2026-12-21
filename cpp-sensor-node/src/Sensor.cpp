#include "Sensor.h"

#include <chrono>

namespace {
long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
}  // namespace

Sensor::Sensor(std::string id, SensorType type, std::unique_ptr<ISensorDriver> driver)
    : id_(std::move(id)), type_(type), driver_(std::move(driver)) {}

bool Sensor::init() {
    return driver_->init();
}

std::optional<Reading> Sensor::read() {
    const std::optional<double> value = driver_->read();
    if (!value) {
        return std::nullopt;
    }
    return Reading{id_, typeToString(type_), *value, nowMs()};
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
