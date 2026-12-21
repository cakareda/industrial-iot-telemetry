// Compares the fixed-rate and the adaptive sampling strategy on one simulated
// hour of operation for the node's three sensors. It runs in milliseconds:
// time is simulated, nothing really sleeps.
//
// Run with:  ./build/power_benchmark
//
// NOTE: this counts measurements, messages and time spent in low-power mode.
// It does not measure energy: that needs real hardware and a power meter.

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "hal/SimulatedSensorDriver.h"
#include "power/AdaptiveSampler.h"

namespace {
using Ms = AdaptiveSampler::Ms;

constexpr Ms kSimulatedTime = std::chrono::hours(1);

struct SensorSpec {
    std::string id;
    double min;
    double max;
    double deadband;
    unsigned seed;  // same seed for both strategies: same signal, fair comparison
};

struct Result {
    long samples = 0;
    long published = 0;
    Ms lowPowerTime{0};
};

Result simulate(const SensorSpec& spec, const AdaptiveSampler::Config& config) {
    SimulatedSensorDriver driver(spec.min, spec.max, /*faultRate=*/0.0, spec.seed);
    driver.init();
    AdaptiveSampler sampler(config);

    Result result;
    Ms now{0};
    while (now < kSimulatedTime) {
        const auto value = driver.read();
        const auto decision = sampler.onSample(*value, now);
        if (decision.lowPower) {
            result.lowPowerTime += decision.nextInterval;
        }
        now += decision.nextInterval;
    }
    result.samples = sampler.stats().samples;
    result.published = sampler.stats().published;
    return result;
}

void printRow(const char* mode, const Result& r) {
    const double minutes = std::chrono::duration<double, std::ratio<60>>(kSimulatedTime).count();
    const double lowPowerPct = 100.0 * r.lowPowerTime.count() / kSimulatedTime.count();
    std::printf("  %-9s %8ld %10ld %13.1f %14.0f%%\n", mode, r.samples, r.published,
                r.published / minutes, lowPowerPct);
}
}  // namespace

int main() {
    const std::vector<SensorSpec> sensors = {
        {"temp-01", 18.0, 95.0, 0.5, 1},
        {"temp-02", 18.0, 95.0, 0.5, 2},
        {"pressure-01", 0.8, 12.5, 0.05, 3},
    };

    Result totalFixed;
    Result totalAdaptive;

    std::printf("Simulated time: 1 hour per sensor\n\n");
    for (const auto& spec : sensors) {
        AdaptiveSampler::Config adaptive{};
        adaptive.deadband = spec.deadband;

        const Result fixed = simulate(spec, AdaptiveSampler::fixedRate(Ms{2000}));
        const Result adapt = simulate(spec, adaptive);

        std::printf("%s (deadband %.2f)\n", spec.id.c_str(), spec.deadband);
        std::printf("  %-9s %8s %10s %13s %15s\n", "mode", "samples", "messages", "messages/min",
                    "low-power time");
        printRow("fixed 2s", fixed);
        printRow("adaptive", adapt);
        std::printf("\n");

        totalFixed.samples += fixed.samples;
        totalFixed.published += fixed.published;
        totalAdaptive.samples += adapt.samples;
        totalAdaptive.published += adapt.published;
    }

    std::printf("All sensors: %ld -> %ld messages (%.0f%% fewer), %ld -> %ld samples (%.0f%% fewer)\n",
                totalFixed.published, totalAdaptive.published,
                100.0 * (totalFixed.published - totalAdaptive.published) / totalFixed.published,
                totalFixed.samples, totalAdaptive.samples,
                100.0 * (totalFixed.samples - totalAdaptive.samples) / totalFixed.samples);
    return 0;
}
