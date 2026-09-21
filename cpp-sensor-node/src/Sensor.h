#pragma once

#include <random>
#include <string>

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

class Sensor {
public:
    Sensor(std::string id, SensorType type);

    Reading generateReading();

    const std::string& id() const { return id_; }

private:
    std::string id_;
    SensorType type_;
    std::mt19937 rng_;
    std::uniform_real_distribution<double> dist_;

    static std::string typeToString(SensorType type);
};
