#pragma once

#include <cstdint>
#include <optional>

// Hardware abstraction layer (HAL): the interface every sensor driver implements.
//
// The rest of the program only talks to this interface, so a simulated driver
// and a real one (I2C, SPI, ADC...) are interchangeable, and code that uses a
// driver can be unit-tested with a fake one.
//
// A class with only pure virtual functions ("= 0") is C++'s version of a
// Java interface.
class ISensorDriver {
public:
    // Virtual destructor: deleting a driver through an ISensorDriver pointer
    // (e.g. inside std::unique_ptr<ISensorDriver>) calls the right destructor.
    virtual ~ISensorDriver() = default;

    // Prepares the device. Returns false if the device does not respond.
    virtual bool init() = 0;

    // Reads one value in physical units (degrees C, bar...).
    // Returns an empty optional if the read failed.
    virtual std::optional<double> read() = 0;

    // Puts the device into (or takes it out of) its low-power mode.
    // On a real chip this writes a power-control register.
    virtual void setLowPower(bool enabled) = 0;

    // Current content of the device's 8-bit status register (see Register.h).
    virtual std::uint8_t status() const = 0;
};
