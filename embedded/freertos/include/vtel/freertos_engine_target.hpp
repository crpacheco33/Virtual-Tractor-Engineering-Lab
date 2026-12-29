#pragma once

#include "vtel/engine_ecu.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

struct FirmwareTaskObservation {
    std::string name;
    std::string ecu;
    std::uint32_t period_ms = 0;
    std::uint32_t priority = 0;
    std::uint64_t run_count = 0;
    std::string state;
    std::string model;
};

struct HostTaskTrace {
    std::string name;
    std::uint64_t host_start_ns = 0;
    std::uint64_t host_complete_ns = 0;
    std::uint64_t duration_ns = 0;
    std::uint32_t period_ms = 0;
    bool host_period_overrun = false;
};

class FreertosEngineTarget {
public:
    static FreertosEngineTarget& instance();

    void bind(EngineEcu* ecu);
    void run_due_tasks(bool acquire_due, bool control_due, bool can_due, bool diagnostics_due);
    std::vector<FirmwareTaskObservation> observations() const;
    std::vector<HostTaskTrace> host_traces() const;
    bool started() const { return started_; }
    const char* target_name() const { return "freertos-posix-host"; }

private:
    FreertosEngineTarget() = default;
    void ensure_started();

    EngineEcu* ecu_ = nullptr;
    bool started_ = false;
};

}  // namespace vtel
