#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

inline constexpr std::size_t kMaxSchedulerEvents = 512;
inline constexpr std::size_t kMaxNativeSamples = 200;
inline constexpr std::uint32_t kMaxSchedulerTasks = 8;
inline constexpr std::uint64_t kMaxHorizonMs = 200;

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
    std::string loadavg;
    std::string probe_mode = "read_only";
};

struct SchedulerTaskConfig {
    std::string name;
    std::uint32_t id = 0;
    std::uint32_t priority = 0;
    std::uint32_t period_ms = 0;
    std::uint32_t deadline_ms = 0;
    std::uint32_t execution_ms = 0;
    bool uses_mutex = false;
    std::uint64_t first_release_ms = 0;
    bool periodic = true;
};

struct SchedulerConfig {
    std::string scenario = "feasible";
    std::uint64_t horizon_ms = 40;
    bool priority_inheritance = false;
    std::vector<SchedulerTaskConfig> tasks;
};

struct SchedulerEvent {
    std::uint64_t simulation_time_ns = 0;
    std::string task;
    std::string state;
    std::uint32_t priority = 0;
    std::uint32_t effective_priority = 0;
    std::string mutex_owner;
    std::uint32_t job_id = 0;
};

struct SchedulerModelReport {
    std::string provenance = "simulated";
    std::string clock_domain = "simulation";
    std::string scenario = "feasible";
    std::vector<SchedulerTaskConfig> tasks;
    std::vector<SchedulerEvent> events;
    std::uint64_t deadline_misses = 0;
    bool events_truncated = false;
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

struct HistogramBin {
    std::uint64_t lower_ns = 0;
    std::uint64_t upper_ns = 0;
    std::uint32_t count = 0;
};

struct NativeExperimentConfig {
    std::string policy = "SCHED_OTHER";
    bool pin_affinity = false;
    int cpu = 0;
    std::uint32_t samples = 20;
    std::uint32_t period_us = 10000;
    std::uint64_t work_ns = 150000;
    std::uint32_t repetitions = 1;
    std::uint64_t watchdog_ns = 2000000000ull;
};

struct NativeExperimentReport {
    bool ran = false;
    bool skipped = false;
    std::string skip_reason;
    std::string policy;
    std::string provenance = "native_observed";
    std::string clock_domain = "host_monotonic";
    bool affinity_pinned = false;
    bool affinity_verified = false;
    int cpu = -1;
    std::uint32_t period_us = 0;
    std::uint32_t cycles = 0;
    std::uint32_t repetitions = 1;
    std::uint64_t work_ns = 0;
    std::uint64_t min_latency_ns = 0;
    std::uint64_t avg_latency_ns = 0;
    std::uint64_t median_latency_ns = 0;
    std::uint64_t p95_latency_ns = 0;
    std::uint64_t p99_latency_ns = 0;
    std::uint64_t p999_latency_ns = 0;
    std::uint64_t max_latency_ns = 0;
    std::uint64_t jitter_ns = 0;
    std::uint64_t jitter_range_ns = 0;
    std::uint64_t max_execution_ns = 0;
    std::uint64_t deadline_misses = 0;
    double cpu_utilization = 0.0;
    bool wcet_claimed = false;
    std::vector<TimingSample> samples;
    std::vector<HistogramBin> latency_histogram;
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
    std::vector<SchedulerEvent> without_inherit_events;
    std::vector<SchedulerEvent> with_inherit_events;
    std::string notes;
};

struct FreertosExperimentReport {
    bool ran = false;
    bool skipped = false;
    std::string skip_reason;
    std::string provenance = "freertos_host";
    std::string clock_domain = "host_monotonic";
    std::uint64_t deadline_overruns = 0;
    std::uint64_t high_wait_without_inherit_ns = 0;
    std::uint64_t high_wait_with_inherit_ns = 0;
    std::vector<SchedulerEvent> events;
    std::string notes;
};

struct ExperimentEnvironment {
    std::string kernel;
    int cpu_count = 0;
    std::string loadavg;
    std::string notes;
};

struct ExperimentStatus {
    std::string state = "idle";
    std::uint32_t progress_percent = 0;
    std::string detail;
    bool busy = false;
};

struct ExperimentRequest {
    std::string scenario = "feasible";
    NativeExperimentConfig native;
    bool run_native = true;
    bool run_freertos = true;
};

struct RealtimeLabReport {
    RtCapability capability;
    ExperimentStatus status;
    ExperimentEnvironment environment;
    SchedulerModelReport model;
    SchedulerModelReport overload_model;
    NativeExperimentReport normal;
    NativeExperimentReport affinity;
    NativeExperimentReport fifo;
    NativeExperimentReport rr;
    InversionReport modeled_inversion;
    InversionReport native_inversion;
    FreertosExperimentReport freertos_experiment;
    std::string comparison_notes;
};

SchedulerConfig default_scheduler_config(const std::string& scenario);
RtCapability probe_rt_capability();
SchedulerModelReport run_scheduler_model();
SchedulerModelReport run_scheduler_model(const SchedulerConfig& config);
NativeExperimentReport run_native_experiment(const std::string& policy, bool pin_affinity);
NativeExperimentReport run_native_experiment(const NativeExperimentConfig& config);
InversionReport run_modeled_priority_inversion();
InversionReport run_native_priority_inversion();
FreertosExperimentReport run_freertos_host_experiment();
RealtimeLabReport run_realtime_lab();
RealtimeLabReport run_realtime_lab(const ExperimentRequest& request);
std::string realtime_report_json(const RealtimeLabReport& report);
std::string realtime_export_json(const RealtimeLabReport& report);

class ExperimentController {
public:
    ExperimentController();
    ~ExperimentController();

    ExperimentController(const ExperimentController&) = delete;
    ExperimentController& operator=(const ExperimentController&) = delete;

    bool start(const ExperimentRequest& request, std::string& error);
    ExperimentStatus status() const;
    RealtimeLabReport report() const;
    void shutdown();

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace vtel
