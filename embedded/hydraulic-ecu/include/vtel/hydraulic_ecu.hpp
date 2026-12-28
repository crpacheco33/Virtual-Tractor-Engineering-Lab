#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal_context.hpp"

#include <cstdint>
#include <optional>

namespace vtel {

class HydraulicEcu {
public:
    static constexpr std::uint64_t kControlPeriodNs = 20'000'000;
    static constexpr std::uint64_t kCanPeriodNs = 100'000'000;
    static constexpr double kTargetPressureBar = 40.0;

    explicit HydraulicEcu(HalContext& hal);

    void reset();
    void run_control();
    void publish_can();

    EngineStateId state() const { return state_; }
    EngineFaultCode fault() const { return fault_; }
    std::uint16_t valve_permille() const { return valve_permille_; }
    std::uint16_t sequence() const { return sequence_; }
    std::uint64_t control_steps() const { return control_steps_; }
    std::optional<double> last_pressure_bar() const { return last_pressure_bar_; }

private:
    HalContext& hal_;
    EngineStateId state_ = EngineStateId::Initializing;
    EngineFaultCode fault_ = EngineFaultCode::None;
    std::uint16_t valve_permille_ = 0;
    std::uint16_t sequence_ = 0;
    std::uint64_t control_steps_ = 0;
    std::optional<double> last_pressure_bar_;
};

}  // namespace vtel
