#include "vtel/can_frame.hpp"
#include "vtel/laboratory.hpp"
#include "vtel/tolerances.hpp"

#include <iostream>
#include <vector>

namespace {

bool traces_match(const std::vector<vtel::LaboratoryTraceSample>& left,
                  const std::vector<vtel::LaboratoryTraceSample>& right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
        if (left[i].simulation_time_ns != right[i].simulation_time_ns) {
            return false;
        }
        if (left[i].ecu_state != right[i].ecu_state || left[i].ecu_fault != right[i].ecu_fault) {
            return false;
        }
        if (!vtel::nearly_equal(left[i].plant.engine_rpm, right[i].plant.engine_rpm, 0.01) ||
            !vtel::nearly_equal(left[i].plant.coolant_temperature_c,
                                right[i].plant.coolant_temperature_c, 0.01)) {
            return false;
        }
    }
    return true;
}

int fail(const char* message) {
    std::cerr << "engine_scenario failed: " << message << '\n';
    return 1;
}

}  // namespace

int main() {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.set_load_percent(20.0);
    lab.engine_start();
    lab.set_throttle_percent(40.0);
    lab.step_n(50);

    const auto after_start = lab.plant().read_snapshot();
    if (after_start.engine_rpm <= 0.0) {
        return fail("rpm did not rise after start and throttle");
    }

    lab.set_throttle_percent(70.0);
    lab.step_n(50);
    const auto after_throttle = lab.plant().read_snapshot();
    if (after_throttle.engine_rpm <= after_start.engine_rpm) {
        return fail("rpm did not increase after throttle increase");
    }
    if (after_throttle.coolant_temperature_c <= 20.0) {
        return fail("temperature did not move coherently after start");
    }

    bool saw_frame = false;
    while (const auto frame = lab.receive_analyzer()) {
        const vtel::DecodeResult decoded = vtel::decode_engine_ecu_frame(*frame);
        if (decoded.quality != vtel::DecodeQuality::Good) {
            return fail("published frame failed educational decode");
        }
        saw_frame = true;
    }
    if (!saw_frame) {
        return fail("no educational CAN frames were published");
    }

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
    if (!saw_warning) {
        return fail("ECU did not enter WARNING from ADC temperature");
    }
    if (!saw_fault || lab.ecu().fault() != vtel::EngineFaultCode::OvertempCritical) {
        return fail("ECU did not latch FAULT from cooling-loss heating");
    }

    lab.clear_cooling_loss();
    lab.set_throttle_percent(0.0);
    for (int i = 0; i < 30000; ++i) {
        lab.step();
        if (lab.plant().read_snapshot().coolant_temperature_c <= 100.0) {
            break;
        }
    }
    if (lab.plant().read_snapshot().coolant_temperature_c > 100.0) {
        return fail("temperature did not recover below 100 degC");
    }
    lab.step_n(20);
    if (lab.ecu().state() != vtel::EngineStateId::Fault) {
        return fail("FAULT cleared without an explicit recovery command");
    }

    lab.clear_ecu_fault();
    lab.step();
    if (lab.ecu().state() == vtel::EngineStateId::Fault) {
        return fail("explicit clear did not release a recovered FAULT");
    }

    const auto control_before_disconnect = lab.ecu().control_steps();
    lab.disconnect_analyzer();
    lab.step_n(30);
    if (lab.ecu().control_steps() <= control_before_disconnect) {
        return fail("control stopped after analyzer disconnect");
    }

    lab.subscribe_analyzer();
    lab.engine_start();
    lab.set_throttle_percent(40.0);
    // Fill the analyzer queue by publishing without receiving.
    lab.step_n(400);
    if (lab.analyzer_queue_depth() < vtel::kSubscriberQueueCapacity) {
        return fail("analyzer queue did not reach capacity");
    }
    const auto drops_before = lab.analyzer_drops();
    const auto control_before_saturation = lab.ecu().control_steps();
    lab.step_n(50);
    if (lab.ecu().control_steps() <= control_before_saturation) {
        return fail("control stopped after telemetry queue saturation");
    }
    if (lab.analyzer_drops() <= drops_before) {
        return fail("saturated analyzer queue did not count drops");
    }

    vtel::Laboratory replay_a;
    vtel::Laboratory replay_b;
    auto run_script = [](vtel::Laboratory& laboratory) {
        laboratory.reset(1);
        laboratory.set_load_percent(20.0);
        laboratory.engine_start();
        laboratory.set_throttle_percent(55.0);
        laboratory.step_n(80);
        laboratory.inject_cooling_loss();
        laboratory.step_n(40);
    };
    run_script(replay_a);
    run_script(replay_b);
    if (!traces_match(replay_a.trace(), replay_b.trace())) {
        return fail("reset and replay traces differed beyond tolerance");
    }

    std::cout << "engine_scenario passed\n";
    std::cout << "final_rpm=" << after_throttle.engine_rpm << '\n';
    std::cout << "fault_latched=1\n";
    return 0;
}
