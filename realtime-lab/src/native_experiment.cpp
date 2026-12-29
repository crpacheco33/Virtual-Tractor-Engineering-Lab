#include "vtel/realtime_lab.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <time.h>

namespace vtel {
namespace {

constexpr std::uint32_t kCycles = 20;
constexpr std::uint32_t kPeriodUs = 10000;
constexpr std::uint64_t kWatchdogNs = 2000000000ull;
constexpr std::uint64_t kWorkNs = 150000ull;

std::uint64_t monotonic_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}

void busy_work() {
    const std::uint64_t start = monotonic_ns();
    volatile std::uint64_t sink = 0;
    while (monotonic_ns() - start < kWorkNs) {
        sink = sink + 1;
    }
    (void)sink;
}

int policy_from_name(const std::string& policy) {
    if (policy == "SCHED_FIFO") {
        return SCHED_FIFO;
    }
    if (policy == "SCHED_RR") {
        return SCHED_RR;
    }
    return SCHED_OTHER;
}

NativeExperimentReport skipped(const std::string& policy, const std::string& reason) {
    NativeExperimentReport report;
    report.skipped = true;
    report.skip_reason = reason;
    report.policy = policy;
    report.notes = "Native result was not fabricated.";
    return report;
}

}  // namespace

NativeExperimentReport run_native_experiment(const std::string& policy, bool pin_affinity) {
    const RtCapability capability = probe_rt_capability();
    if (policy == "SCHED_FIFO" && !capability.sched_fifo) {
        return skipped(policy, capability.fifo_reason);
    }
    if (policy == "SCHED_RR" && !capability.sched_rr) {
        return skipped(policy, capability.rr_reason);
    }
    if (pin_affinity && !capability.affinity) {
        return skipped(policy + "+affinity", capability.affinity_reason);
    }

    NativeExperimentReport report;
    report.ran = true;
    report.policy = pin_affinity ? policy + "+affinity" : policy;
    report.period_us = kPeriodUs;
    report.cycles = kCycles;
    report.notes =
        "Host-monotonic measurements of a finite SCHED experiment. Observed maximum latency is not a proven WCET.";

    cpu_set_t original_affinity{};
    const bool have_original_affinity = pthread_getaffinity_np(pthread_self(), sizeof(original_affinity), &original_affinity) == 0;
    if (pin_affinity) {
        cpu_set_t set{};
        CPU_ZERO(&set);
        CPU_SET(0, &set);
        if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == 0) {
            report.affinity_pinned = true;
            report.cpu = 0;
        }
    }

    if (policy != "SCHED_OTHER") {
        sched_param param{};
        param.sched_priority = 1;
        if (pthread_setschedparam(pthread_self(), policy_from_name(policy), &param) != 0) {
            return skipped(policy, std::string("unable to apply ") + policy);
        }
    }

    const std::uint64_t experiment_start = monotonic_ns();
    std::uint64_t release = experiment_start + 1000000ull;
    std::uint64_t latency_sum = 0;
    report.min_latency_ns = UINT64_MAX;

    for (std::uint32_t i = 0; i < kCycles; ++i) {
        if (monotonic_ns() - experiment_start > kWatchdogNs) {
            report.notes += " Watchdog stopped the experiment.";
            break;
        }
        timespec abstime{};
        abstime.tv_sec = static_cast<time_t>(release / 1000000000ull);
        abstime.tv_nsec = static_cast<long>(release % 1000000000ull);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &abstime, nullptr);

        TimingSample sample;
        sample.release_ns = release;
        sample.start_ns = monotonic_ns();
        busy_work();
        sample.completion_ns = monotonic_ns();
        sample.latency_ns = sample.start_ns > sample.release_ns ? sample.start_ns - sample.release_ns : 0;
        sample.execution_ns = sample.completion_ns - sample.start_ns;
        sample.deadline_miss = sample.completion_ns > sample.release_ns + static_cast<std::uint64_t>(kPeriodUs) * 1000ull;
        if (sample.deadline_miss) {
            ++report.deadline_misses;
        }
        report.min_latency_ns = std::min(report.min_latency_ns, sample.latency_ns);
        report.max_latency_ns = std::max(report.max_latency_ns, sample.latency_ns);
        report.max_execution_ns = std::max(report.max_execution_ns, sample.execution_ns);
        latency_sum += sample.latency_ns;
        report.samples.push_back(sample);
        release += static_cast<std::uint64_t>(kPeriodUs) * 1000ull;
    }

    if (policy != "SCHED_OTHER") {
        sched_param restore{};
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &restore);
    }
    if (pin_affinity && have_original_affinity) {
        pthread_setaffinity_np(pthread_self(), sizeof(original_affinity), &original_affinity);
    }

    if (!report.samples.empty()) {
        report.avg_latency_ns = latency_sum / report.samples.size();
        report.jitter_ns = report.max_latency_ns - report.min_latency_ns;
    } else {
        report.min_latency_ns = 0;
    }
    report.wcet_claimed = false;
    return report;
}

InversionReport run_native_priority_inversion() {
    const RtCapability capability = probe_rt_capability();
    InversionReport report;
    report.provenance = "native_observed";
    report.clock_domain = "host_monotonic";
    if (!capability.sched_fifo) {
        report.skipped = true;
        report.skip_reason = capability.fifo_reason;
        report.notes = "Native priority inversion requires SCHED_FIFO and was not simulated as a native result.";
        return report;
    }

    auto measure = [](bool inherit) -> std::uint64_t {
        pthread_mutex_t mutex;
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_setprotocol(&attr, inherit ? PTHREAD_PRIO_INHERIT : PTHREAD_PRIO_NONE);
        pthread_mutex_init(&mutex, &attr);

        struct Shared {
            pthread_mutex_t* mutex = nullptr;
            std::uint64_t high_wait_ns = 0;
        } shared;
        shared.mutex = &mutex;

        auto low = [](void* arg) -> void* {
            auto* state = static_cast<Shared*>(arg);
            pthread_mutex_lock(state->mutex);
            const std::uint64_t start = monotonic_ns();
            while (monotonic_ns() - start < 20000000ull) {
            }
            pthread_mutex_unlock(state->mutex);
            return nullptr;
        };
        auto medium = [](void*) -> void* {
            const std::uint64_t start = monotonic_ns();
            while (monotonic_ns() - start < 15000000ull) {
            }
            return nullptr;
        };
        auto high = [](void* arg) -> void* {
            auto* state = static_cast<Shared*>(arg);
            const std::uint64_t start = monotonic_ns();
            pthread_mutex_lock(state->mutex);
            state->high_wait_ns = monotonic_ns() - start;
            pthread_mutex_unlock(state->mutex);
            return nullptr;
        };

        pthread_t low_thread{};
        pthread_t medium_thread{};
        pthread_t high_thread{};
        pthread_attr_t low_attr;
        pthread_attr_t medium_attr;
        pthread_attr_t high_attr;
        auto configure = [](pthread_attr_t* thread_attr, int priority) {
            pthread_attr_init(thread_attr);
            pthread_attr_setinheritsched(thread_attr, PTHREAD_EXPLICIT_SCHED);
            pthread_attr_setschedpolicy(thread_attr, SCHED_FIFO);
            sched_param param{};
            param.sched_priority = priority;
            pthread_attr_setschedparam(thread_attr, &param);
        };
        configure(&low_attr, 1);
        configure(&medium_attr, 2);
        configure(&high_attr, 3);
        pthread_create(&low_thread, &low_attr, low, &shared);
        timespec pause{};
        pause.tv_nsec = 2000000;
        nanosleep(&pause, nullptr);
        pthread_create(&high_thread, &high_attr, high, &shared);
        pthread_create(&medium_thread, &medium_attr, medium, nullptr);
        pthread_join(low_thread, nullptr);
        pthread_join(medium_thread, nullptr);
        pthread_join(high_thread, nullptr);
        pthread_mutex_destroy(&mutex);
        pthread_mutexattr_destroy(&attr);
        pthread_attr_destroy(&low_attr);
        pthread_attr_destroy(&medium_attr);
        pthread_attr_destroy(&high_attr);
        return shared.high_wait_ns;
    };

    report.ran = true;
    report.high_wait_without_inherit_ns = measure(false);
    report.high_wait_with_inherit_ns = measure(true);
    report.inheritance_reduced_wait = report.high_wait_with_inherit_ns < report.high_wait_without_inherit_ns;
    report.notes = "Native FIFO priority-inversion comparison. Host load can change the observed waits.";
    return report;
}

RealtimeLabReport run_realtime_lab() {
    RealtimeLabReport report;
    report.capability = probe_rt_capability();
    report.model = run_scheduler_model();
    report.normal = run_native_experiment("SCHED_OTHER", false);
    report.affinity = run_native_experiment("SCHED_OTHER", true);
    report.fifo = run_native_experiment("SCHED_FIFO", false);
    report.rr = run_native_experiment("SCHED_RR", false);
    report.modeled_inversion = run_modeled_priority_inversion();
    report.native_inversion = run_native_priority_inversion();
    return report;
}

}  // namespace vtel
