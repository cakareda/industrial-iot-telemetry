#include "hal/SimulatedSensorDriver.h"

#include <algorithm>

#include "hal/Register.h"

SimulatedSensorDriver::SimulatedSensorDriver(double minValue, double maxValue, double faultRate,
                                             unsigned seed)
    : minValue_(minValue),
      maxValue_(maxValue),
      rng_(seed),
      fault_(faultRate),
      level_(std::uniform_real_distribution<double>(500.0, 3500.0)(rng_)) {}

bool SimulatedSensorDriver::init() {
    statusReg_ = 0;  // reset: all flags off
    reg::setBit(statusReg_, reg::kReady);
    return true;
}

void SimulatedSensorDriver::setLowPower(bool enabled) {
    if (enabled) {
        reg::setBit(statusReg_, reg::kLowPower);
    } else {
        reg::clearBit(statusReg_, reg::kLowPower);
    }
}

void SimulatedSensorDriver::simulateConversion() {
    // Move the simulated physical value: slow drift, sometimes a jump.
    level_ += drift_(rng_);
    if (jump_(rng_)) {
        level_ += jumpSize_(rng_);
    }
    level_ = std::clamp(level_, 0.0, static_cast<double>(kAdcMax));

    const auto raw = static_cast<std::uint16_t>(level_);
    // Split the 12-bit value into two bytes, most significant byte first.
    dataMsb_ = static_cast<std::uint8_t>(raw >> 8);    // upper bits
    dataLsb_ = static_cast<std::uint8_t>(raw & 0xFF);  // lower 8 bits
    reg::setBit(statusReg_, reg::kDataReady);
}

std::optional<double> SimulatedSensorDriver::read() {
    // A driver must refuse to work before init(), like real hardware.
    if (!reg::isBitSet(statusReg_, reg::kReady)) {
        return std::nullopt;
    }

    // Simulated bus/device failure.
    if (fault_(rng_)) {
        reg::setBit(statusReg_, reg::kError);
        return std::nullopt;
    }
    reg::clearBit(statusReg_, reg::kError);

    simulateConversion();

    // Wait until the device says the data is ready ("polling"). On real
    // hardware this loop is the reason the register must be volatile: without
    // it the compiler could read the register once and loop forever.
    while (!reg::isBitSet(statusReg_, reg::kDataReady)) {
    }

    const std::uint16_t raw = reg::fromBigEndian(dataMsb_, dataLsb_);
    reg::clearBit(statusReg_, reg::kDataReady);  // the value has been consumed

    // Scale the raw ADC count to physical units.
    return minValue_ + (maxValue_ - minValue_) * raw / kAdcMax;
}
