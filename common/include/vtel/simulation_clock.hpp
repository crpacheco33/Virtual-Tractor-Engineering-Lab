#pragma once

#include <cstdint>

namespace vtel {

// Simulation time is independent from host execution time.
class SimulationClock {
public:
    static constexpr std::uint64_t kDefaultStepNs = 10'000'000;

    explicit SimulationClock(std::uint64_t step_ns = kDefaultStepNs) : step_ns_(step_ns) {}

    std::uint64_t now_ns() const { return now_ns_; }
    std::uint64_t step_ns() const { return step_ns_; }

    void reset() { now_ns_ = 0; }

    void advance() { now_ns_ += step_ns_; }

    bool task_due(std::uint64_t period_ns) const {
        return period_ns != 0 && (now_ns_ % period_ns) == 0;
    }

private:
    std::uint64_t now_ns_ = 0;
    std::uint64_t step_ns_ = kDefaultStepNs;
};

}  // namespace vtel
