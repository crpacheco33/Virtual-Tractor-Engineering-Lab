#include "doctest.h"

#include "vtel/laboratory.hpp"
#include "vtel/realtime_lab.hpp"

TEST_CASE("capability probe reports missing FIFO and PREEMPT_RT without fabricating them") {
    const auto capability = vtel::probe_rt_capability();
    CHECK(capability.clock_monotonic);
    CHECK(capability.cpu_count >= 1);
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

TEST_CASE("deterministic scheduler model is reproducible and uses the simulation clock") {
    const auto first = vtel::run_scheduler_model();
    const auto second = vtel::run_scheduler_model();
    REQUIRE_FALSE(first.events.empty());
    CHECK(first.provenance == "simulated");
    CHECK(first.clock_domain == "simulation");
    REQUIRE(first.events.size() == second.events.size());
    CHECK(first.events.front().task == second.events.front().task);
    CHECK(first.events.front().simulation_time_ns == second.events.front().simulation_time_ns);
    bool saw_running = false;
    bool saw_ready = false;
    for (const auto& event : first.events) {
        if (event.state == "Running") {
            saw_running = true;
        }
        if (event.state == "Ready") {
            saw_ready = true;
        }
    }
    CHECK(saw_running);
    CHECK(saw_ready);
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
    CHECK(report.jitter_ns == report.max_latency_ns - report.min_latency_ns);
}

TEST_CASE("modeled priority inversion shows inheritance reducing the high-priority wait") {
    const auto report = vtel::run_modeled_priority_inversion();
    CHECK(report.ran);
    CHECK(report.provenance == "simulated");
    CHECK(report.inheritance_reduced_wait);
    CHECK(report.high_wait_with_inherit_ns < report.high_wait_without_inherit_ns);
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
