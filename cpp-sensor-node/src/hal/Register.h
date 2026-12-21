#pragma once

#include <cstdint>

// Helpers to work with hardware registers, the way embedded C/C++ code does.
namespace reg {

// Bits of the (simulated) 8-bit status register:
//
//   bit:   7   6   5   4   3          2       1            0
//        [ -   -   -   -   LOW_POWER  ERROR   DATA_READY   READY ]
constexpr unsigned kReady = 0;      // device initialised
constexpr unsigned kDataReady = 1;  // a new conversion is waiting to be read
constexpr unsigned kError = 2;      // the last operation failed
constexpr unsigned kLowPower = 3;   // device is in low-power mode

// 1 shifted left by "bit" positions: mask(3) == 0b0000'1000
constexpr std::uint8_t mask(unsigned bit) {
    return static_cast<std::uint8_t>(1u << bit);
}

// The register parameter is "volatile" because on real hardware it is memory
// that the device itself can change at any time (see SimulatedSensorDriver.h).

// OR with the mask: turns the bit on, leaves the others unchanged.
inline void setBit(volatile std::uint8_t& r, unsigned bit) {
    r = static_cast<std::uint8_t>(r | mask(bit));
}

// AND with the inverted mask (~): turns the bit off, leaves the others unchanged.
inline void clearBit(volatile std::uint8_t& r, unsigned bit) {
    r = static_cast<std::uint8_t>(r & ~mask(bit));
}

// XOR with the mask: flips the bit.
inline void toggleBit(volatile std::uint8_t& r, unsigned bit) {
    r = static_cast<std::uint8_t>(r ^ mask(bit));
}

// AND with the mask: non-zero only if the bit is on.
constexpr bool isBitSet(std::uint8_t r, unsigned bit) {
    return (r & mask(bit)) != 0;
}

// Many I2C/SPI sensors send a 16-bit value as two bytes, most significant byte
// first (big-endian). Building the value with shifts gives the same result on
// every CPU, whatever the CPU's own byte order (x86 and most ARM chips are
// little-endian).
constexpr std::uint16_t fromBigEndian(std::uint8_t msb, std::uint8_t lsb) {
    return static_cast<std::uint16_t>((msb << 8) | lsb);
}

}  // namespace reg
