#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal_context.hpp"

#include <cstdint>
#include <optional>

namespace vtel {

class VehicleControlUnit {
public:
    static constexpr std::uint64_t kControlPeriodNs = 50'000'000;
    static constexpr std::uint64_t kCanPeriodNs = 100'000'000;

    explicit VehicleControlUnit(HalContext& hal);

    void reset();
    void observe_bus();
    void run_control();
    void publish_can();

    EngineStateId state() const { return state_; }
    EngineStateId engine_state() const { return engine_state_; }
    std::uint8_t gear() const { return gear_; }
    std::uint16_t sequence() const { return sequence_; }
    std::uint64_t control_steps() const { return control_steps_; }

private:
    HalContext& hal_;
    EngineStateId state_ = EngineStateId::Initializing;
    EngineStateId engine_state_ = EngineStateId::Initializing;
    EngineFaultCode engine_fault_ = EngineFaultCode::None;
    std::uint8_t gear_ = 0;
    std::uint8_t flags_ = 0;
    std::uint16_t sequence_ = 0;
    std::uint64_t control_steps_ = 0;
    std::optional<double> last_rpm_;
    bool engine_running_ = false;
};

}  // namespace vtel
