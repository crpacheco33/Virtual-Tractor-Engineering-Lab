#include "doctest.h"

#include "vtel/laboratory.hpp"

TEST_CASE("engine ECU moves from initializing to running") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.step();
    CHECK((lab.ecu().state() == vtel::EngineStateId::Standby ||
           lab.ecu().state() == vtel::EngineStateId::Running));
    lab.engine_start();
    lab.step();
    CHECK(lab.ecu().state() == vtel::EngineStateId::Running);
}

TEST_CASE("cooling loss drives WARNING then latched FAULT from ADC samples") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.set_load_percent(40.0);
    lab.engine_start();
    lab.set_throttle_percent(80.0);
    lab.step_n(30);
    lab.inject_cooling_loss();

    bool saw_warning = false;
    bool saw_fault = false;
    for (int i = 0; i < 20000; ++i) {
        lab.step();
        if (lab.ecu().state() == vtel::EngineStateId::Warning) {
            saw_warning = true;
        }
        if (lab.ecu().state() == vtel::EngineStateId::Fault) {
            saw_fault = true;
            break;
        }
    }

    CHECK(saw_warning);
    CHECK(saw_fault);
    CHECK(lab.ecu().fault_latched());
    CHECK(lab.ecu().fault() == vtel::EngineFaultCode::OvertempCritical);

    lab.clear_cooling_loss();
    lab.set_throttle_percent(0.0);
    for (int i = 0; i < 30000; ++i) {
        lab.step();
        if (lab.plant().read_snapshot().coolant_temperature_c <= 100.0) {
            break;
        }
    }
    lab.step_n(10);
    CHECK(lab.ecu().state() == vtel::EngineStateId::Fault);

    lab.clear_ecu_fault();
    lab.step();
    CHECK(lab.ecu().state() != vtel::EngineStateId::Fault);
}

TEST_CASE("disconnected analyzer does not stop ECU control") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.engine_start();
    lab.step_n(5);
    const auto before = lab.ecu().control_steps();
    lab.disconnect_analyzer();
    lab.step_n(25);
    CHECK(lab.ecu().control_steps() == before + 25);
}

TEST_CASE("saturated analyzer queue does not stop ECU control") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.engine_start();
    lab.set_throttle_percent(30.0);
    lab.step_n(400);
    CHECK(lab.analyzer_queue_depth() == vtel::kSubscriberQueueCapacity);
    const auto drops_before = lab.analyzer_drops();
    const auto control_before = lab.ecu().control_steps();
    lab.step_n(40);
    CHECK(lab.ecu().control_steps() == control_before + 40);
    CHECK(lab.analyzer_drops() > drops_before);
}

TEST_CASE("laboratory replay matches within documented tolerances") {
    auto run = [](vtel::Laboratory& lab) {
        lab.reset(1);
        lab.engine_start();
        lab.set_throttle_percent(60.0);
        lab.step_n(60);
    };

    vtel::Laboratory a;
    vtel::Laboratory b;
    run(a);
    run(b);
    REQUIRE(a.trace().size() == b.trace().size());
    for (std::size_t i = 0; i < a.trace().size(); ++i) {
        CHECK(a.trace()[i].ecu_state == b.trace()[i].ecu_state);
        CHECK(a.trace()[i].plant.engine_rpm == doctest::Approx(b.trace()[i].plant.engine_rpm).epsilon(0.0001));
        CHECK(a.trace()[i].plant.coolant_temperature_c ==
              doctest::Approx(b.trace()[i].plant.coolant_temperature_c).epsilon(0.0001));
    }
}
