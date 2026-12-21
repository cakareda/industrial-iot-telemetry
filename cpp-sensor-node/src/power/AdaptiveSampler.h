#pragma once

#include <chrono>
#include <optional>

// Energy-saving sampling strategy for a battery-powered sensor.
//
// On a wireless device the radio (sending a message) costs much more energy
// than measuring, and sleeping costs almost nothing. So:
//
//  1. Deadband: publish only if the value moved more than `deadband` since the
//     last published value. Small noise is not sent.
//  2. Adaptive interval: while the value is stable, double the time to the
//     next measurement (1 s -> 2 s -> 4 s ... up to maxInterval) and let the
//     device sleep in low-power mode. On a real change, go back to minInterval.
//  3. Heartbeat: publish at least every `heartbeat`, even if nothing changed,
//     so the receiver can tell "stable" from "dead".
//
// The class never sleeps or reads the clock itself: the caller passes the
// current time. That makes it easy to unit-test and to simulate hours of
// operation in milliseconds (see tools/power_benchmark.cpp).
class AdaptiveSampler {
public:
    using Ms = std::chrono::milliseconds;

    struct Config {
        double deadband;  // in the sensor's unit (degrees C, bar...)
        Ms minInterval{1000};
        Ms maxInterval{16000};
        Ms heartbeat{60000};
    };

    // A fixed-rate configuration (every sample is published), for comparison.
    static Config fixedRate(Ms interval) { return Config{-1.0, interval, interval, interval}; }

    struct Decision {
        bool publish;       // send this value?
        Ms nextInterval;    // how long to wait before the next measurement
        bool lowPower;      // the device can go to low-power mode until then
    };

    struct Stats {
        long samples = 0;    // measurements taken
        long published = 0;  // messages sent
    };

    explicit AdaptiveSampler(Config config);

    // Call after every successful measurement.
    Decision onSample(double value, Ms now);

    const Stats& stats() const { return stats_; }

private:
    Config config_;
    Ms interval_;
    std::optional<double> lastPublished_;
    Ms lastPublishedAt_{0};
    Stats stats_;
};
