#include "doctest.h"

#include "vtel/api_service.hpp"
#include "vtel/laboratory.hpp"
#include "vtel/pipeline_runtime.hpp"
#include "vtel/realtime_lab.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

namespace {

bool events_equal(const vtel::SchedulerModelReport& left, const vtel::SchedulerModelReport& right) {
    if (left.events.size() != right.events.size() || left.deadline_misses != right.deadline_misses) {
        return false;
    }
    for (std::size_t i = 0; i < left.events.size(); ++i) {
        if (left.events[i].simulation_time_ns != right.events[i].simulation_time_ns ||
            left.events[i].task != right.events[i].task || left.events[i].state != right.events[i].state ||
            left.events[i].priority != right.events[i].priority || left.events[i].job_id != right.events[i].job_id) {
            return false;
        }
    }
    return true;
}

bool has_state(const vtel::SchedulerModelReport& report, const std::string& state) {
    for (const auto& event : report.events) {
        if (event.state == state) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("capability probe is read-only and reports missing FIFO without fabricating it") {
    const auto capability = vtel::probe_rt_capability();
    CHECK(capability.clock_monotonic);
    CHECK(capability.cpu_count >= 1);
    CHECK(capability.probe_mode == "read_only");
    if (!capability.sched_fifo) {
        CHECK_FALSE(capability.fifo_reason.empty());
        const auto fifo = vtel::run_native_experiment("SCHED_FIFO", false);
        CHECK(fifo.skipped);
        CHECK_FALSE(fifo.ran);
        CHECK(fifo.samples.empty());
    }
    if (!capability.preempt_rt) {
        CHECK(capability.preempt_rt_reason.find("PREEMPT_RT") != std::string::npos);
    }
}

TEST_CASE("deterministic scheduler model is reproducible and records preemption") {
    const auto first = vtel::run_scheduler_model();
    const auto second = vtel::run_scheduler_model();
    REQUIRE_FALSE(first.events.empty());
    CHECK(first.provenance == "simulated");
    CHECK(first.clock_domain == "simulation");
    CHECK(events_equal(first, second));
    CHECK(has_state(first, "Running"));
    CHECK(has_state(first, "Ready"));
    CHECK(has_state(first, "Preempted"));
    CHECK(has_state(first, "Complete"));
    CHECK(first.deadline_misses == 0);
}

TEST_CASE("overload scenario produces deadline misses and equal-priority order is deterministic") {
    const auto overload = vtel::run_scheduler_model(vtel::default_scheduler_config("overload"));
    CHECK(overload.deadline_misses > 0);
    CHECK(has_state(overload, "DeadlineMiss"));

    const auto equal = vtel::run_scheduler_model(vtel::default_scheduler_config("equal_priority"));
    REQUIRE_FALSE(equal.events.empty());
    CHECK(equal.events.front().task == "Alpha");
    const auto equal_again = vtel::run_scheduler_model(vtel::default_scheduler_config("equal_priority"));
    CHECK(events_equal(equal, equal_again));
}

TEST_CASE("configurable scheduler accepts an explicit task set") {
    vtel::SchedulerConfig config;
    config.scenario = "custom";
    config.horizon_ms = 20;
    config.tasks = {{"OnlyTask", 1, 1, 10, 10, 2, false, 0, true}};
    const auto report = vtel::run_scheduler_model(config);
    CHECK(report.scenario == "custom");
    CHECK_FALSE(report.events.empty());
    CHECK(report.deadline_misses == 0);
}

TEST_CASE("unprivileged native experiment records host monotonic latency without claiming WCET") {
    const auto report = vtel::run_native_experiment("SCHED_OTHER", false);
    REQUIRE(report.ran);
    CHECK_FALSE(report.skipped);
    CHECK(report.provenance == "native_observed");
    CHECK(report.clock_domain == "host_monotonic");
    CHECK(report.wcet_claimed == false);
    CHECK(report.samples.size() == report.cycles);
    CHECK(report.max_latency_ns >= report.min_latency_ns);
    CHECK(report.jitter_range_ns == report.max_latency_ns - report.min_latency_ns);
    CHECK(report.median_latency_ns >= report.min_latency_ns);
    CHECK(report.p95_latency_ns >= report.median_latency_ns);
    CHECK(report.p99_latency_ns >= report.p95_latency_ns);
    CHECK_FALSE(report.latency_histogram.empty());
}

TEST_CASE("affinity experiment verifies the CPU mask when pinning succeeds") {
    const auto capability = vtel::probe_rt_capability();
    const auto report = vtel::run_native_experiment("SCHED_OTHER", true);
    if (!capability.affinity) {
        CHECK(report.skipped);
        return;
    }
    if (report.ran) {
        CHECK(report.affinity_pinned);
        CHECK(report.affinity_verified);
        CHECK(report.cpu == 0);
    } else {
        CHECK(report.skipped);
        CHECK_FALSE(report.skip_reason.empty());
    }
}

TEST_CASE("modeled priority inversion computes waits from mutex events") {
    const auto report = vtel::run_modeled_priority_inversion();
    CHECK(report.ran);
    CHECK(report.provenance == "simulated");
    CHECK(report.high_wait_without_inherit_ns > 0);
    CHECK(report.high_wait_with_inherit_ns > 0);
    CHECK(report.inheritance_reduced_wait);
    CHECK(report.high_wait_with_inherit_ns < report.high_wait_without_inherit_ns);
    bool saw_inherit = false;
    bool saw_restore = false;
    bool saw_wait = false;
    for (const auto& event : report.with_inherit_events) {
        if (event.state == "PriorityInherit") {
            saw_inherit = true;
        }
        if (event.state == "PriorityRestore") {
            saw_restore = true;
        }
        if (event.state == "MutexWait") {
            saw_wait = true;
        }
    }
    CHECK(saw_inherit);
    CHECK(saw_restore);
    CHECK(saw_wait);
    CHECK(report.high_wait_without_inherit_ns != 14000000ull);
}

TEST_CASE("experiment controller rejects concurrent starts and publishes status") {
    vtel::ExperimentController controller;
    vtel::ExperimentRequest request;
    request.run_freertos = false;
    request.native.samples = 4;
    request.native.period_us = 2000;
    request.native.work_ns = 50000;
    std::string error;
    REQUIRE(controller.start(request, error));
    CHECK_FALSE(controller.start(request, error));
    CHECK(error.find("already running") != std::string::npos);
    for (int i = 0; i < 200 && controller.status().busy; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK_FALSE(controller.status().busy);
    CHECK(controller.status().state == "completed");
    CHECK(controller.report().normal.ran);
}

TEST_CASE("API starts a realtime experiment asynchronously and exports JSON") {
    const std::string path = "/tmp/vtel-p6-api.sqlite";
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    vtel::ApiService api(runtime);
    const auto started = std::chrono::steady_clock::now();
    const auto ack = api.handle("POST", "/realtime/run",
                                "{\"request_id\":\"rt1\",\"samples\":4,\"period_us\":2000,\"work_ns\":50000}");
    const auto elapsed = std::chrono::steady_clock::now() - started;
    CHECK(ack.status == 200);
    CHECK(ack.body.find("started") != std::string::npos);
    CHECK(elapsed < std::chrono::milliseconds(200));
    const auto snapshot = api.handle("GET", "/snapshot", "");
    CHECK(snapshot.status == 200);
    CHECK(snapshot.body.find("\"realtime\"") != std::string::npos);
    CHECK(snapshot.body.find("read_only") != std::string::npos);
    for (int i = 0; i < 300; ++i) {
        const auto status = api.handle("GET", "/snapshot", "");
        if (status.body.find("\"busy\":false") != std::string::npos &&
            status.body.find("\"ran\":true") != std::string::npos) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto exported = api.handle("GET", "/realtime/export", "");
    CHECK(exported.status == 200);
    CHECK(exported.body.find("latency_histogram") != std::string::npos);
    CHECK(exported.body.find("<!doctype html>") == std::string::npos);
}

TEST_CASE("FreeRTOS host traces use the host monotonic clock and stay bounded") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.engine_start();
    lab.step_n(20);
    const auto traces = lab.firmware_host_traces();
    REQUIRE_FALSE(traces.empty());
    CHECK(traces.size() <= 32);
    CHECK(traces.back().duration_ns > 0);
}

TEST_CASE("FreeRTOS scheduling experiment runs in a helper process or skips honestly") {
    const auto report = vtel::run_freertos_host_experiment();
    if (report.skipped) {
        CHECK_FALSE(report.skip_reason.empty());
        CHECK(report.events.empty());
        return;
    }
    CHECK(report.ran);
    CHECK(report.provenance == "freertos_host");
    CHECK_FALSE(report.events.empty());
}
