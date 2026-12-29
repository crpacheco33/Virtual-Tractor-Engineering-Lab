#include "vtel/realtime_lab.hpp"

#include "rt_internal.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <time.h>

namespace vtel {
namespace {

std::uint64_t monotonic_ns() {
    timespec ts{};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}

void busy_work(std::uint64_t work_ns) {
    const std::uint64_t start = monotonic_ns();
    volatile std::uint64_t sink = 0;
    while (monotonic_ns() - start < work_ns) {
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

class ThreadSchedGuard {
public:
    ThreadSchedGuard() {
        saved_ok_ = pthread_getschedparam(pthread_self(), &saved_policy_, &saved_param_) == 0 &&
                    pthread_getaffinity_np(pthread_self(), sizeof(saved_affinity_), &saved_affinity_) == 0;
    }

    ~ThreadSchedGuard() { restore(); }

    bool saved() const { return saved_ok_; }

    bool apply_policy(int policy, int priority, std::string& error) {
        if (policy == SCHED_OTHER) {
            return true;
        }
        sched_param param{};
        param.sched_priority = priority;
        const int rc = pthread_setschedparam(pthread_self(), policy, &param);
        if (rc != 0) {
            error = std::string("unable to apply scheduler policy: ") + std::strerror(rc);
            return false;
        }
        int actual_policy = 0;
        sched_param actual{};
        if (pthread_getschedparam(pthread_self(), &actual_policy, &actual) != 0 || actual_policy != policy ||
            actual.sched_priority != priority) {
            error = "scheduler policy verification failed";
            return false;
        }
        changed_policy_ = true;
        return true;
    }

    bool pin_cpu(int cpu, std::string& error) {
        cpu_set_t set{};
        CPU_ZERO(&set);
        CPU_SET(static_cast<unsigned>(cpu), &set);
        const int rc = pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
        if (rc != 0) {
            error = std::string("unable to pin CPU affinity: ") + std::strerror(rc);
            return false;
        }
        cpu_set_t actual{};
        if (pthread_getaffinity_np(pthread_self(), sizeof(actual), &actual) != 0 || !CPU_ISSET(static_cast<unsigned>(cpu), &actual) ||
            CPU_COUNT(&actual) != 1) {
            error = "CPU affinity verification failed";
            return false;
        }
        changed_affinity_ = true;
        return true;
    }

    void restore() {
        if (!saved_ok_) {
            return;
        }
        if (changed_policy_) {
            pthread_setschedparam(pthread_self(), saved_policy_, &saved_param_);
            changed_policy_ = false;
        }
        if (changed_affinity_) {
            pthread_setaffinity_np(pthread_self(), sizeof(saved_affinity_), &saved_affinity_);
            changed_affinity_ = false;
        }
    }

private:
    bool saved_ok_ = false;
    bool changed_policy_ = false;
    bool changed_affinity_ = false;
    int saved_policy_ = SCHED_OTHER;
    sched_param saved_param_{};
    cpu_set_t saved_affinity_{};
};

NativeExperimentConfig sanitize(NativeExperimentConfig config) {
    if (config.samples == 0 || config.samples > kMaxNativeSamples) {
        config.samples = 20;
    }
    if (config.period_us == 0) {
        config.period_us = 10000;
    }
    if (config.work_ns == 0) {
        config.work_ns = 150000;
    }
    if (config.repetitions == 0) {
        config.repetitions = 1;
    }
    if (config.watchdog_ns == 0) {
        config.watchdog_ns = 2000000000ull;
    }
    if (config.cpu < 0) {
        config.cpu = 0;
    }
    return config;
}

}  // namespace

NativeExperimentReport run_native_experiment(const std::string& policy, bool pin_affinity) {
    NativeExperimentConfig config;
    config.policy = policy;
    config.pin_affinity = pin_affinity;
    return run_native_experiment(config);
}

NativeExperimentReport run_native_experiment(const NativeExperimentConfig& input) {
    const NativeExperimentConfig config = sanitize(input);
    const RtCapability capability = probe_rt_capability();
    if (config.policy == "SCHED_FIFO" && !capability.sched_fifo) {
        return skipped(config.policy, capability.fifo_reason);
    }
    if (config.policy == "SCHED_RR" && !capability.sched_rr) {
        return skipped(config.policy, capability.rr_reason);
    }
    if (config.pin_affinity && !capability.affinity) {
        return skipped(config.policy + "+affinity", capability.affinity_reason);
    }

    NativeExperimentReport report;
    report.policy = config.pin_affinity ? config.policy + "+affinity" : config.policy;
    report.period_us = config.period_us;
    report.cycles = config.samples;
    report.repetitions = config.repetitions;
    report.work_ns = config.work_ns;
    report.notes =
        "Host-monotonic measurements of a finite scheduling experiment. Observed maximum latency is not a proven WCET.";

    ThreadSchedGuard guard;
    if (!guard.saved()) {
        return skipped(report.policy, "unable to save original scheduler policy or affinity");
    }

    std::string error;
    if (config.pin_affinity) {
        if (!guard.pin_cpu(config.cpu, error)) {
            return skipped(report.policy, error);
        }
        report.affinity_pinned = true;
        report.affinity_verified = true;
        report.cpu = config.cpu;
    }
    if (!guard.apply_policy(policy_from_name(config.policy), 1, error)) {
        return skipped(report.policy, error);
    }

    const std::uint64_t experiment_start = monotonic_ns();
    std::uint64_t release = experiment_start + 1000000ull;
    report.min_latency_ns = UINT64_MAX;

    for (std::uint32_t repeat = 0; repeat < config.repetitions; ++repeat) {
        for (std::uint32_t i = 0; i < config.samples; ++i) {
            if (monotonic_ns() - experiment_start > config.watchdog_ns) {
                report.notes += " Watchdog stopped the experiment.";
                break;
            }
            timespec abstime{};
            abstime.tv_sec = static_cast<time_t>(release / 1000000000ull);
            abstime.tv_nsec = static_cast<long>(release % 1000000000ull);
            const int sleep_rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &abstime, nullptr);
            if (sleep_rc != 0 && sleep_rc != EINTR) {
                report.notes += " clock_nanosleep failed.";
                break;
            }

            TimingSample sample;
            sample.release_ns = release;
            sample.start_ns = monotonic_ns();
            busy_work(config.work_ns);
            sample.completion_ns = monotonic_ns();
            sample.latency_ns = sample.start_ns > sample.release_ns ? sample.start_ns - sample.release_ns : 0;
            sample.execution_ns = sample.completion_ns > sample.start_ns ? sample.completion_ns - sample.start_ns : 0;
            sample.deadline_miss =
                sample.completion_ns > sample.release_ns + static_cast<std::uint64_t>(config.period_us) * 1000ull;
            report.samples.push_back(sample);
            release += static_cast<std::uint64_t>(config.period_us) * 1000ull;
        }
    }

    const std::uint64_t wall_ns = monotonic_ns() - experiment_start;
    guard.restore();

    if (report.samples.empty()) {
        report.skipped = true;
        report.skip_reason = "native experiment collected no samples";
        report.notes = "Native result was not fabricated.";
        return report;
    }

    report.ran = true;
    report.cycles = static_cast<std::uint32_t>(report.samples.size());
    finalize_native_metrics(report, wall_ns);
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
        pthread_mutex_t mutex{};
        pthread_mutexattr_t attr{};
        if (pthread_mutexattr_init(&attr) != 0) {
            return 0;
        }
        if (pthread_mutexattr_setprotocol(&attr, inherit ? PTHREAD_PRIO_INHERIT : PTHREAD_PRIO_NONE) != 0) {
            pthread_mutexattr_destroy(&attr);
            return 0;
        }
        if (pthread_mutex_init(&mutex, &attr) != 0) {
            pthread_mutexattr_destroy(&attr);
            return 0;
        }

        struct Shared {
            pthread_mutex_t* mutex = nullptr;
            std::uint64_t high_wait_ns = 0;
            bool high_started = false;
        } shared;
        shared.mutex = &mutex;

        auto low = [](void* arg) -> void* {
            auto* state = static_cast<Shared*>(arg);
            if (pthread_mutex_lock(state->mutex) != 0) {
                return nullptr;
            }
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
            state->high_started = true;
            if (pthread_mutex_lock(state->mutex) == 0) {
                state->high_wait_ns = monotonic_ns() - start;
                pthread_mutex_unlock(state->mutex);
            }
            return nullptr;
        };

        pthread_attr_t low_attr{};
        pthread_attr_t medium_attr{};
        pthread_attr_t high_attr{};
        auto configure = [](pthread_attr_t* thread_attr, int priority) -> bool {
            if (pthread_attr_init(thread_attr) != 0) {
                return false;
            }
            if (pthread_attr_setinheritsched(thread_attr, PTHREAD_EXPLICIT_SCHED) != 0) {
                return false;
            }
            if (pthread_attr_setschedpolicy(thread_attr, SCHED_FIFO) != 0) {
                return false;
            }
            sched_param param{};
            param.sched_priority = priority;
            return pthread_attr_setschedparam(thread_attr, &param) == 0;
        };

        std::uint64_t wait_ns = 0;
        pthread_t low_thread{};
        pthread_t medium_thread{};
        pthread_t high_thread{};
        bool created_low = false;
        bool created_medium = false;
        bool created_high = false;
        if (configure(&low_attr, 1) && configure(&medium_attr, 2) && configure(&high_attr, 3)) {
            created_low = pthread_create(&low_thread, &low_attr, low, &shared) == 0;
            timespec pause{};
            pause.tv_nsec = 2000000;
            nanosleep(&pause, nullptr);
            created_high = pthread_create(&high_thread, &high_attr, high, &shared) == 0;
            created_medium = pthread_create(&medium_thread, &medium_attr, medium, nullptr) == 0;
            if (created_low) {
                pthread_join(low_thread, nullptr);
            }
            if (created_medium) {
                pthread_join(medium_thread, nullptr);
            }
            if (created_high) {
                pthread_join(high_thread, nullptr);
            }
            wait_ns = shared.high_wait_ns;
        }
        pthread_mutex_destroy(&mutex);
        pthread_mutexattr_destroy(&attr);
        pthread_attr_destroy(&low_attr);
        pthread_attr_destroy(&medium_attr);
        pthread_attr_destroy(&high_attr);
        return wait_ns;
    };

    report.high_wait_without_inherit_ns = measure(false);
    report.high_wait_with_inherit_ns = measure(true);
    if (report.high_wait_without_inherit_ns == 0 && report.high_wait_with_inherit_ns == 0) {
        report.skipped = true;
        report.skip_reason = "native FIFO inversion threads could not be created";
        report.notes = "Native result was not fabricated.";
        return report;
    }
    report.ran = true;
    report.inheritance_reduced_wait = report.high_wait_with_inherit_ns < report.high_wait_without_inherit_ns;
    report.notes = "Native FIFO priority-inversion comparison. Host load can change the observed waits.";
    return report;
}

}  // namespace vtel
