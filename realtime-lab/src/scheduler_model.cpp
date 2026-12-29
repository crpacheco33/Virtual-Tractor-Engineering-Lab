#include "vtel/realtime_lab.hpp"

#include <string>
#include <vector>

namespace vtel {
namespace {

struct ModelTask {
    std::string name;
    std::uint32_t priority = 0;
    std::uint32_t period_ms = 0;
    std::uint32_t execution_ms = 0;
    std::uint32_t remaining_ms = 0;
    std::uint64_t next_release_ms = 0;
    std::uint64_t deadline_ms = 0;
    bool ready = false;
};

void emit(SchedulerModelReport& report, std::uint64_t time_ms, const ModelTask& task, const char* state) {
    SchedulerEvent event;
    event.simulation_time_ns = time_ms * 1000000ull;
    event.task = task.name;
    event.state = state;
    event.priority = task.priority;
    report.events.push_back(event);
}

}  // namespace

SchedulerModelReport run_scheduler_model() {
    SchedulerModelReport report;
    report.notes =
        "Deterministic fixed-priority preemptive model on the simulation clock. This is not a host measurement.";

    std::vector<ModelTask> tasks = {
        {"HighControl", 3, 10, 2, 0, 0, 10, false},
        {"MediumSense", 2, 20, 4, 0, 0, 20, false},
        {"LowLog", 1, 40, 6, 0, 0, 40, false},
    };

    constexpr std::uint64_t kHorizonMs = 40;
    std::string running;
    for (std::uint64_t time_ms = 0; time_ms < kHorizonMs; ++time_ms) {
        for (auto& task : tasks) {
            if (time_ms == task.next_release_ms) {
                if (task.ready && task.remaining_ms > 0 && time_ms > task.deadline_ms) {
                    ++report.deadline_misses;
                }
                task.remaining_ms = task.execution_ms;
                task.ready = true;
                task.deadline_ms = time_ms + task.period_ms;
                task.next_release_ms = time_ms + task.period_ms;
                emit(report, time_ms, task, "Ready");
            }
        }

        ModelTask* selected = nullptr;
        for (auto& task : tasks) {
            if (task.ready && task.remaining_ms > 0) {
                if (selected == nullptr || task.priority > selected->priority) {
                    selected = &task;
                }
            }
        }

        if (selected == nullptr) {
            running.clear();
            continue;
        }
        if (running != selected->name) {
            if (!running.empty()) {
                for (auto& task : tasks) {
                    if (task.name == running && task.remaining_ms > 0) {
                        emit(report, time_ms, task, "Ready");
                    }
                }
            }
            emit(report, time_ms, *selected, "Running");
            running = selected->name;
        }
        --selected->remaining_ms;
        if (selected->remaining_ms == 0) {
            selected->ready = false;
            if (time_ms + 1 > selected->deadline_ms) {
                ++report.deadline_misses;
            }
            emit(report, time_ms + 1, *selected, "Blocked");
            running.clear();
        }
    }
    return report;
}

InversionReport run_modeled_priority_inversion() {
    InversionReport report;
    report.ran = true;
    report.provenance = "simulated";
    report.clock_domain = "simulation";
    // Educational tick counts: low holds the mutex for 8 ms; medium runs 6 ms of unrelated work.
    report.high_wait_without_inherit_ns = 14ull * 1000000ull;
    report.high_wait_with_inherit_ns = 8ull * 1000000ull;
    report.inheritance_reduced_wait = true;
    report.notes =
        "Modeled inversion: without inheritance the medium task delays the high waiter; priority inheritance lets the low holder finish first.";
    return report;
}

}  // namespace vtel
