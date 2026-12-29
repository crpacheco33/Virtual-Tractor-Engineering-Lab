#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal_context.hpp"
#include "vtel/uds.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace vtel {

enum class EcuCommand {
    Start,
    Stop,
    Shutdown,
    ClearFault,
    Reset
};

class EngineEcu {
public:
    static constexpr std::uint64_t kAcquirePeriodNs = 20'000'000;
    static constexpr std::uint64_t kControlPeriodNs = 10'000'000;
    static constexpr std::uint64_t kCanPeriodNs = 100'000'000;
    static constexpr std::uint64_t kDiagnosticsPeriodNs = 1'000'000'000;

    explicit EngineEcu(HalContext& hal);

    void reset();
    void queue_command(EcuCommand command);
    void set_throttle_percent(double throttle_percent);
    void acquire_sensors();
    void run_control();
    void publish_can();
    void run_diagnostics();
    void poll_diagnostic_requests();

    EngineStateId state() const { return state_; }
    EngineFaultCode fault() const { return fault_; }
    bool fault_latched() const { return fault_latched_; }
    std::uint16_t sequence() const { return sequence_; }
    std::uint64_t control_steps() const { return control_steps_; }
    std::uint64_t publish_attempts() const { return publish_attempts_; }
    std::uint64_t diagnostic_cycles() const { return diagnostic_cycles_; }
    std::uint8_t diagnostic_session() const { return uds_session_.session; }
    const std::string& last_diagnostic_summary() const { return last_diagnostic_summary_; }
    std::optional<double> last_temperature_c() const { return last_temperature_c_; }
    std::optional<double> last_rpm() const { return last_rpm_; }
    bool has_sample() const { return has_sample_; }

private:
    void apply_command(EcuCommand command);
    void observe_temperature();
    void write_outputs();
    std::uint16_t cooling_duty_from_temperature(double temperature_c) const;

    HalContext& hal_;
    EngineStateId state_ = EngineStateId::Initializing;
    EngineFaultCode fault_ = EngineFaultCode::None;
    bool fault_latched_ = false;
    EngineFaultCode latched_fault_ = EngineFaultCode::None;
    double throttle_percent_ = 0.0;
    bool has_sample_ = false;
    bool sample_valid_ = false;
    std::optional<double> last_temperature_c_;
    std::optional<double> last_rpm_;
    std::uint16_t sequence_ = 0;
    std::uint64_t control_steps_ = 0;
    std::uint64_t publish_attempts_ = 0;
    std::uint64_t diagnostic_cycles_ = 0;
    std::deque<EcuCommand> commands_;
    UdsSession uds_session_{};
    std::string last_diagnostic_summary_;
};

}  // namespace vtel
