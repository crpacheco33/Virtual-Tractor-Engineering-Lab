#include "doctest.h"

#include "vtel/laboratory.hpp"
#include "vtel/plant.hpp"
#include "vtel/simulation_clock.hpp"
#include "vtel/tolerances.hpp"

TEST_CASE("pause does not advance simulation time") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.step();
    const auto time_after_step = lab.clock().now_ns();
    lab.pause();
    lab.step();
    CHECK(lab.clock().now_ns() == time_after_step);
    lab.resume();
    lab.step();
    CHECK(lab.clock().now_ns() == time_after_step + vtel::SimulationClock::kDefaultStepNs);
}

TEST_CASE("same seed and inputs replay plant traces") {
    vtel::Plant a;
    vtel::Plant b;
    a.reset(1);
    b.reset(1);
    a.set_engine_running(true);
    b.set_engine_running(true);
    a.apply_actuators(600, 500);
    b.apply_actuators(600, 500);

    for (int i = 0; i < 100; ++i) {
        a.step(10'000'000);
        b.step(10'000'000);
        const auto sa = a.read_snapshot();
        const auto sb = b.read_snapshot();
        CHECK(vtel::nearly_equal(sa.engine_rpm, sb.engine_rpm, 0.01));
        CHECK(vtel::nearly_equal(sa.coolant_temperature_c, sb.coolant_temperature_c, 0.01));
    }
}

TEST_CASE("throttle pwm raises rpm and cooling loss raises temperature") {
    vtel::Plant healthy;
    vtel::Plant faulted;
    healthy.reset(1);
    faulted.reset(1);
    healthy.set_engine_running(true);
    faulted.set_engine_running(true);
    healthy.apply_actuators(800, 700);
    faulted.apply_actuators(800, 700);
    faulted.inject_fault(vtel::PlantFault::CoolingLoss);

    for (int i = 0; i < 400; ++i) {
        healthy.step(10'000'000);
        faulted.step(10'000'000);
    }

    CHECK(healthy.read_snapshot().engine_rpm > 1000.0);
    CHECK(faulted.read_snapshot().coolant_temperature_c > healthy.read_snapshot().coolant_temperature_c);
}

TEST_CASE("reset restores the initial plant snapshot") {
    vtel::Plant plant;
    plant.reset(1);
    plant.set_engine_running(true);
    plant.apply_actuators(500, 500);
    plant.step(10'000'000);
    plant.reset(1);
    const auto snapshot = plant.read_snapshot();
    CHECK(snapshot.engine_rpm == 0.0);
    CHECK(snapshot.coolant_temperature_c == 20.0);
    CHECK(snapshot.fuel_level_percent == 100.0);
    CHECK(snapshot.battery_voltage_v == 12.4);
}
