#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

struct RtCapability {
    bool clock_monotonic = false;
    bool affinity = false;
    bool sched_fifo = false;
    bool sched_rr = false;
    bool preempt_rt = false;
    int cpu_count = 0;
    int rtprio_limit = 0;
    std::string fifo_reason;
    std::string rr_reason;
    std::string affinity_reason;
    std::string preempt_rt_reason;
    std::string kernel;
};

struct SchedulerEvent {
    std::uint64_t simulation_time_ns = 0;
    std::string task;
    std::string state;
    std::uint32_t priority = 0;
};

struct SchedulerModelReport {
    std::string provenance = "simulated";
    std::string clock_domain = "simulation";
    std::vector<SchedulerEvent> events;
    std::uint64_t deadline_misses = 0;
    std::string notes;
};

struct TimingSample {
    std::uint64_t release_ns = 0;
    std::uint64_t start_ns = 0;
    std::uint64_t completion_ns = 0;
    std::uint64_t latency_ns = 0;
    std::uint64_t execution_ns = 0;
    bool deadline_miss = false;
};

struct NativeExperimentReport {
    bool ran = false;
    bool skipped = false;
    std::string skip_reason;
    std::string policy;
    std::string provenance = "native_observed";
    std::string clock_domain = "host_monotonic";
    bool affinity_pinned = false;
    int cpu = -1;
    std::uint32_t period_us = 0;
    std::uint32_t cycles = 0;
    std::uint64_t min_latency_ns = 0;
    std::uint64_t avg_latency_ns = 0;
    std::uint64_t max_latency_ns = 0;
    std::uint64_t jitter_ns = 0;
    std::uint64_t max_execution_ns = 0;
    std::uint64_t deadline_misses = 0;
    bool wcet_claimed = false;
    std::vector<TimingSample> samples;
    std::string notes;
};

struct InversionReport {
    bool ran = false;
    bool skipped = false;
    std::string skip_reason;
    std::string provenance;
    std::string clock_domain;
    std::uint64_t high_wait_without_inherit_ns = 0;
    std::uint64_t high_wait_with_inherit_ns = 0;
    bool inheritance_reduced_wait = false;
    std::string notes;
};

struct RealtimeLabReport {
    RtCapability capability;
    SchedulerModelReport model;
    NativeExperimentReport normal;
    NativeExperimentReport affinity;
    NativeExperimentReport fifo;
    NativeExperimentReport rr;
    InversionReport modeled_inversion;
    InversionReport native_inversion;
};

RtCapability probe_rt_capability();
SchedulerModelReport run_scheduler_model();
NativeExperimentReport run_native_experiment(const std::string& policy, bool pin_affinity);
InversionReport run_modeled_priority_inversion();
InversionReport run_native_priority_inversion();
RealtimeLabReport run_realtime_lab();
std::string realtime_report_json(const RealtimeLabReport& report);

}  // namespace vtel
