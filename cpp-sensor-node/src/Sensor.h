#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "hal/ISensorDriver.h"

enum class SensorType {
    Temperature,
    Pressure
};

struct Reading {
    std::string sensorId;
    std::string sensorType;
    double value;
    long long timestampMs;
};

// A logical sensor: an id and a type on top of a hardware driver.
//
// The driver is passed in from outside (dependency injection), so Sensor works
// with any ISensorDriver: the simulated one, a real one, or a fake one in tests.
class Sensor {
public:
    // Sensor takes ownership of the driver: std::unique_ptr means exactly one
    // owner, and the driver is deleted automatically when the Sensor is (RAII).
    Sensor(std::string id, SensorType type, std::unique_ptr<ISensorDriver> driver);

    // Initialises the driver. Returns false if the device does not respond.
    bool init();

    // Reads the driver and adds id, type and timestamp.
    // Returns an empty optional if the driver could not read a value.
    std::optional<Reading> read();

    void setLowPower(bool enabled) { driver_->setLowPower(enabled); }

    const std::string& id() const { return id_; }
    SensorType type() const { return type_; }
    std::uint8_t driverStatus() const { return driver_->status(); }

private:
    std::string id_;
    SensorType type_;
    std::unique_ptr<ISensorDriver> driver_;

    static std::string typeToString(SensorType type);
};
