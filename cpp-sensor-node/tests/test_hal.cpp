// Unit tests for the hardware abstraction layer, AdaptiveSampler and Sensor.
// Run with:  ctest --test-dir build --output-on-failure
//       or:  ./build/hal_tests

#include <iostream>
#include <memory>
#include <optional>

#include "Sensor.h"
#include "hal/Register.h"
#include "hal/SimulatedSensorDriver.h"
#include "power/AdaptiveSampler.h"

namespace {
int g_failures = 0;
}  // namespace

// Our own CHECK instead of assert(): assert() is removed in Release builds
// (when NDEBUG is defined), so tests built in Release would check nothing.
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond \
                      << std::endl;                                              \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

namespace {

// A fake driver that returns a fixed value. Thanks to the ISensorDriver
// interface, Sensor can be tested without any hardware (not even simulated).
class FakeDriver : public ISensorDriver {
public:
    explicit FakeDriver(std::optional<double> value) : value_(value) {}
    bool init() override { return true; }
    std::optional<double> read() override { return value_; }
    void setLowPower(bool) override {}
    std::uint8_t status() const override { return 0; }

private:
    std::optional<double> value_;
};

void testBitOperations() {
    volatile std::uint8_t r = 0;
    reg::setBit(r, 0);
    CHECK(r == 0b0000'0001);
    reg::setBit(r, 3);
    CHECK(r == 0b0000'1001);
    reg::clearBit(r, 0);
    CHECK(r == 0b0000'1000);
    reg::toggleBit(r, 7);
    CHECK(r == 0b1000'1000);
    reg::toggleBit(r, 7);
    CHECK(r == 0b0000'1000);
    CHECK(reg::isBitSet(r, 3));
    CHECK(!reg::isBitSet(r, 2));
}

void testBigEndian() {
    CHECK(reg::fromBigEndian(0x12, 0x34) == 0x1234);
    CHECK(reg::fromBigEndian(0x0F, 0xFF) == 4095);  // largest 12-bit value
    CHECK(reg::fromBigEndian(0x00, 0x01) == 1);
}

void testDriverRefusesToReadBeforeInit() {
    SimulatedSensorDriver driver(0.0, 100.0);
    CHECK(!driver.read().has_value());
    CHECK(driver.init());
    CHECK(reg::isBitSet(driver.status(), reg::kReady));
    CHECK(driver.read().has_value());
}

void testDriverValuesStayInRange() {
    SimulatedSensorDriver driver(18.0, 95.0);
    driver.init();
    for (int i = 0; i < 1000; ++i) {
        const auto value = driver.read();
        CHECK(value.has_value());
        if (value) {
            CHECK(*value >= 18.0 && *value <= 95.0);
        }
    }
    // DATA_READY is cleared once the value has been read.
    CHECK(!reg::isBitSet(driver.status(), reg::kDataReady));
}

void testDriverReportsFaults() {
    SimulatedSensorDriver driver(0.0, 1.0, /*faultRate=*/1.0);
    driver.init();
    CHECK(!driver.read().has_value());
    CHECK(reg::isBitSet(driver.status(), reg::kError));
    CHECK(reg::isBitSet(driver.status(), reg::kReady));  // still initialised
}

void testDriverLowPowerBit() {
    SimulatedSensorDriver driver(0.0, 1.0);
    driver.init();
    driver.setLowPower(true);
    CHECK(reg::isBitSet(driver.status(), reg::kLowPower));
    CHECK(reg::isBitSet(driver.status(), reg::kReady));  // other bits untouched
    driver.setLowPower(false);
    CHECK(!reg::isBitSet(driver.status(), reg::kLowPower));
}

// --- AdaptiveSampler ----------------------------------------------------------
using Ms = AdaptiveSampler::Ms;

AdaptiveSampler::Config testConfig() {
    AdaptiveSampler::Config config{};
    config.deadband = 0.5;
    config.minInterval = Ms{1000};
    config.maxInterval = Ms{8000};
    config.heartbeat = Ms{30000};
    return config;
}

void testSamplerPublishesFirstValue() {
    AdaptiveSampler sampler(testConfig());
    const auto d = sampler.onSample(20.0, Ms{0});
    CHECK(d.publish);
    CHECK(d.nextInterval == Ms{1000});
}

void testSamplerBacksOffWhileStable() {
    AdaptiveSampler sampler(testConfig());
    sampler.onSample(20.0, Ms{0});
    // Changes inside the deadband: not published, interval doubles up to max.
    auto d = sampler.onSample(20.1, Ms{1000});
    CHECK(!d.publish);
    CHECK(d.nextInterval == Ms{2000});
    d = sampler.onSample(20.2, Ms{3000});
    CHECK(d.nextInterval == Ms{4000});
    d = sampler.onSample(19.9, Ms{7000});
    CHECK(d.nextInterval == Ms{8000});
    CHECK(d.lowPower);
    d = sampler.onSample(20.0, Ms{15000});
    CHECK(d.nextInterval == Ms{8000});  // capped at maxInterval
    CHECK(sampler.stats().samples == 5);
    CHECK(sampler.stats().published == 1);
}

void testSamplerReactsToChange() {
    AdaptiveSampler sampler(testConfig());
    sampler.onSample(20.0, Ms{0});
    sampler.onSample(20.0, Ms{1000});
    sampler.onSample(20.0, Ms{3000});
    const auto d = sampler.onSample(25.0, Ms{7000});  // big change
    CHECK(d.publish);
    CHECK(d.nextInterval == Ms{1000});  // back to fast sampling
    CHECK(!d.lowPower);
}

void testSamplerSendsHeartbeat() {
    AdaptiveSampler sampler(testConfig());
    sampler.onSample(20.0, Ms{0});
    CHECK(!sampler.onSample(20.0, Ms{29000}).publish);
    CHECK(sampler.onSample(20.0, Ms{30000}).publish);  // 30 s without a message
}

void testFixedRatePublishesEverything() {
    AdaptiveSampler sampler(AdaptiveSampler::fixedRate(Ms{2000}));
    for (int i = 0; i < 10; ++i) {
        const auto d = sampler.onSample(20.0, Ms{i * 2000});
        CHECK(d.publish);
        CHECK(d.nextInterval == Ms{2000});
        CHECK(!d.lowPower);
    }
    CHECK(sampler.stats().published == 10);
}

void testSensorUsesInjectedDriver() {
    Sensor sensor("temp-x", SensorType::Temperature, std::make_unique<FakeDriver>(42.5));
    CHECK(sensor.init());
    const auto reading = sensor.read();
    CHECK(reading.has_value());
    if (reading) {
        CHECK(reading->value == 42.5);
        CHECK(reading->sensorId == "temp-x");
        CHECK(reading->sensorType == "temperature");
        CHECK(reading->timestampMs > 0);
    }
}

void testSensorPassesOnFailedRead() {
    Sensor sensor("pressure-x", SensorType::Pressure, std::make_unique<FakeDriver>(std::nullopt));
    CHECK(!sensor.read().has_value());
}

}  // namespace

int main() {
    testBitOperations();
    testBigEndian();
    testDriverRefusesToReadBeforeInit();
    testDriverValuesStayInRange();
    testDriverReportsFaults();
    testDriverLowPowerBit();
    testSamplerPublishesFirstValue();
    testSamplerBacksOffWhileStable();
    testSamplerReactsToChange();
    testSamplerSendsHeartbeat();
    testFixedRatePublishesEverything();
    testSensorUsesInjectedDriver();
    testSensorPassesOnFailedRead();

    if (g_failures == 0) {
        std::cout << "All HAL tests passed" << std::endl;
        return 0;
    }
    std::cerr << g_failures << " check(s) failed" << std::endl;
    return 1;
}
