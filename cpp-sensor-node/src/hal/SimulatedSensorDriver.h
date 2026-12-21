#pragma once

#include <cstdint>
#include <random>

#include "hal/ISensorDriver.h"

// Simulates a sensor chip with a 12-bit ADC behind a tiny register map:
//
//   status register   8 bit       READY / DATA_READY / ERROR bits (Register.h)
//   data registers    2 x 8 bit   last ADC conversion, big-endian (MSB, LSB)
//
// The physical range [minValue, maxValue] is mapped onto the ADC range 0..4095.
class SimulatedSensorDriver : public ISensorDriver {
public:
    static constexpr std::uint16_t kAdcMax = 4095;  // 12-bit ADC: 2^12 - 1

    // faultRate: probability (0.0 .. 1.0) that a read fails, so that the
    // error handling of the rest of the program can be exercised.
    SimulatedSensorDriver(double minValue, double maxValue, double faultRate = 0.0);

    bool init() override;
    std::optional<double> read() override;
    std::uint8_t status() const override { return statusReg_; }

private:
    // On a microcontroller these would be memory-mapped registers, e.g.
    //
    //     auto* status = reinterpret_cast<volatile std::uint8_t*>(0x40012000);
    //
    // "volatile" tells the compiler that the value can change outside the
    // program's control (the hardware writes it), so it must really read the
    // memory on every access instead of reusing a value kept in a CPU register.
    volatile std::uint8_t statusReg_ = 0;
    volatile std::uint8_t dataMsb_ = 0;
    volatile std::uint8_t dataLsb_ = 0;

    double minValue_;
    double maxValue_;
    std::mt19937 rng_;
    std::uniform_int_distribution<int> adc_{0, kAdcMax};
    std::bernoulli_distribution fault_;

    // What the "hardware" does when a conversion is started:
    // writes a raw value into the data registers and sets DATA_READY.
    void simulateConversion();
};
