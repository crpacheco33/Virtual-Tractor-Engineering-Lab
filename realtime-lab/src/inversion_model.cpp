#include "vtel/realtime_lab.hpp"

#include <string>

namespace vtel {
namespace {

std::uint64_t high_wait_ns(const SchedulerModelReport& report) {
    std::uint64_t wait_start = 0;
    bool blocked = false;
    for (const auto& event : report.events) {
        if (event.task != "HighWaiter") {
            continue;
        }
        if (!blocked && (event.state == "MutexWait" || event.state == "Blocked")) {
            wait_start = event.simulation_time_ns;
            blocked = true;
        }
        if (blocked && event.state == "MutexAcquire") {
            return event.simulation_time_ns - wait_start;
        }
    }
    return blocked ? report.events.empty() ? 0 : report.events.back().simulation_time_ns - wait_start : 0;
}

}  // namespace

InversionReport run_modeled_priority_inversion() {
    InversionReport report;
    report.ran = true;
    report.provenance = "simulated";
    report.clock_domain = "simulation";

    const auto without_inherit = run_scheduler_model(default_scheduler_config("inversion_none"));
    const auto with_inherit = run_scheduler_model(default_scheduler_config("inversion_inherit"));
    report.without_inherit_events = without_inherit.events;
    report.with_inherit_events = with_inherit.events;
    report.high_wait_without_inherit_ns = high_wait_ns(without_inherit);
    report.high_wait_with_inherit_ns = high_wait_ns(with_inherit);
    report.inheritance_reduced_wait = report.high_wait_with_inherit_ns < report.high_wait_without_inherit_ns;
    report.notes =
        "Simulated mutex inversion. HighWaiter waits are computed from MutexWait to MutexAcquire events, "
        "with and without priority inheritance. These times are simulation ticks, not host measurements.";
    return report;
}

}  // namespace vtel
