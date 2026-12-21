#include "power/AdaptiveSampler.h"

#include <algorithm>
#include <cmath>

AdaptiveSampler::AdaptiveSampler(Config config)
    : config_(config), interval_(config.minInterval) {}

AdaptiveSampler::Decision AdaptiveSampler::onSample(double value, Ms now) {
    ++stats_.samples;

    const bool first = !lastPublished_.has_value();
    const bool changed = first || std::abs(value - *lastPublished_) > config_.deadband;
    const bool heartbeatDue = !first && now - lastPublishedAt_ >= config_.heartbeat;

    bool publish = false;
    if (changed) {
        // Something is happening: publish and measure fast again.
        interval_ = config_.minInterval;
        publish = true;
    } else {
        // Stable: wait twice as long next time (exponential backoff).
        interval_ = std::min(interval_ * 2, config_.maxInterval);
        publish = heartbeatDue;
    }

    if (publish) {
        lastPublished_ = value;
        lastPublishedAt_ = now;
        ++stats_.published;
    }

    // Low-power mode once we sample at the slowest rate
    // (never in a fixed-rate configuration, where min == max).
    const bool lowPower =
        interval_ == config_.maxInterval && config_.maxInterval > config_.minInterval;

    return Decision{publish, interval_, lowPower};
}
